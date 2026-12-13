"""Build the model-read terminology database from the reviewed JSON source."""

import json
import os
from pathlib import Path
import re
import sqlite3
import sys
from tempfile import NamedTemporaryFile


def unique_object(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Repeated JSON property")
    return result


def build(source, target):
    data = json.loads(source.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    if (data["schema_version"] != 1 or not data["data_version"] or not data["standard_id"]
            or not data["edition"] or not re.fullmatch(r"[0-9a-f]{64}", data["source_sha256"])):
        raise ValueError("Invalid terminology metadata")
    locations = data["locations"]
    terms = data["terms"]
    context_keys = ("namespace", "ln", "do", "da", "fc", "cdc")
    kinds = {
        "abbreviation": set(),
        "ln": set(),
        "do": {"ln", "cdc"},
        "da": {"fc", "cdc"},
        "cdc": set(),
        "fc": {"cdc"},
    }
    target.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=target.parent, delete=False) as file:
        temporary = Path(file.name)
    try:
        db = sqlite3.connect(temporary)
        try:
            db.execute("PRAGMA foreign_keys=ON")
            db.executescript("""
                CREATE TABLE metadata (name TEXT PRIMARY KEY, value TEXT NOT NULL);
                CREATE TABLE location (
                    reference TEXT PRIMARY KEY, section TEXT NOT NULL, print_page INTEGER NOT NULL,
                    pdf_page INTEGER NOT NULL, applicability TEXT
                );
                CREATE TABLE term (
                    id INTEGER PRIMARY KEY, kind TEXT NOT NULL, code TEXT NOT NULL, namespace TEXT NOT NULL,
                    ln TEXT NOT NULL, do_name TEXT NOT NULL, da TEXT NOT NULL, fc TEXT NOT NULL, cdc TEXT NOT NULL,
                    name_zh TEXT NOT NULL, name_en TEXT, review TEXT NOT NULL CHECK(review='verified'),
                    UNIQUE(kind,code,namespace,ln,do_name,da,fc,cdc)
                );
                CREATE TABLE term_location (
                    term INTEGER NOT NULL REFERENCES term(id), reference TEXT NOT NULL REFERENCES location(reference),
                    PRIMARY KEY(term, reference)
                );
                PRAGMA user_version=1;
            """)
            with db:
                db.executemany("INSERT INTO metadata VALUES (?,?)", [(key, data[key]) for key in
                    ("standard_id", "edition", "data_version", "source_sha256")])
                for reference, loc in locations.items():
                    printed, pdf = loc["print_page"], loc["pdf_page"]
                    if not loc["section"] or type(printed) is not int or type(pdf) is not int or not 0 < printed <= pdf:
                        raise ValueError(f"Invalid locator {reference}")
                    db.execute("INSERT INTO location VALUES (?,?,?,?,?)",
                               (reference, loc["section"], printed, pdf, loc.get("applicability")))
                for term in terms:
                    context = term["context"]
                    required = kinds[term["kind"]]
                    references = term["locations"]
                    if (not required <= context.keys() or not context.keys() <= set(context_keys)
                            or not all(isinstance(v, str) and v.strip() for v in context.values())
                            or not term["code"].strip() or not term["name_zh"].strip() or not references):
                        raise ValueError(f"Invalid terminology entry {term['code']}")
                    row = (term["kind"], term["code"], *(context.get(key, "") for key in context_keys),
                           term["name_zh"], term.get("name_en"), term["review"])
                    index = db.execute("INSERT INTO term VALUES (NULL,?,?,?,?,?,?,?,?,?,?,?)", row).lastrowid
                    db.executemany("INSERT INTO term_location VALUES (?,?)", [(index, ref) for ref in references])
        finally:
            db.close()
        os.replace(temporary, target)
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    build(Path(sys.argv[1]), Path(sys.argv[2]))
