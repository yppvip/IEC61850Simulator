#include "SclUnitButton.hpp"
#include "SclUnitEvidence.hpp"
#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QMenu>
#include <QSet>
#include <QWidgetAction>

namespace iec61850sim {
SclUnitButton::SclUnitButton(QWidget* parent) : QToolButton(parent)
{
    setObjectName("SclUnitButton"); setPopupMode(QToolButton::InstantPopup); setMinimumSize(0,0);
    setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed); setMaximumWidth(180); setMenu(new QMenu(this)); Clear();
}
void SclUnitButton::Clear()
{
    menu()->close();
    // QMenu::clear removes submenu actions but does not own their QMenu lifetimes.
    // Release their snapshot-capturing callbacks on context replacement/close.
    qDeleteAll(menu()->findChildren<QMenu*>(QString(),Qt::FindDirectChildrenOnly));
    menu()->clear(); setText(QStringLiteral("单位与倍率")); setEnabled(false);
}
void SclUnitButton::Set(std::shared_ptr<const SclSnapshot> snapshot, std::shared_ptr<const SclUnitPresentation> units,
                        QAbstractItemView* sourceView, std::function<bool()> current)
{
    Clear(); if (!snapshot || !units) return;
    setText(QStringLiteral("单位：")+units->summary.left(36)); setToolTip((units->summary+'\n'+units->status).toHtmlEscaped()); setEnabled(true);
    const auto valid = [this,current = std::move(current)] { return isVisible() && isEnabled() && (!current || current()); };
    auto* summary = new QLabel(menu()); summary->setTextFormat(Qt::PlainText); summary->setWordWrap(true);
    summary->setText(units->summary+'\n'+units->status); summary->setMaximumWidth(320); summary->setMargin(6);
    auto* widget = new QWidgetAction(menu()); widget->setDefaultWidget(summary); menu()->addAction(widget);
    auto* copies = menu()->addMenu(QStringLiteral("复制单位值（完整值）"));
    auto* sources = menu()->addMenu(QStringLiteral("单位原文（独立导航）"));
    for (const auto& value : units->references) {
        auto context = value.unit ? value.unit->objectPath + (value.unit->attributePath.isEmpty() ? QString() : '.' + value.unit->attributePath) : QString();
        context.replace('&',"&&");
        auto* group = copies->addMenu(SclReferenceLabel(value.kind)+(context.isEmpty() ? QString() : " · "+context));
        auto label = value.value.isEmpty() ? QStringLiteral("（空值）") : value.value.left(96);
        if (value.value.size() > 96) label += QStringLiteral("…（复制完整值）");
        label.replace('&',"&&");
        group->addAction(label,this,[valid,value] { if (valid()) QApplication::clipboard()->setText(value.value); });
    }
    auto selection = std::make_shared<SclReferenceTraceSelection>(); selection->snapshot = snapshot;
    selection->values = units->references; selection->sourceView = sourceView; selection->limited = units->limited;
    auto* trace = menu()->addAction(QStringLiteral("查看单位组成关系"),this,[this,valid,selection] { if (valid()) emit OpenTrace(selection); });
    trace->setEnabled(!selection->values.empty()); trace->setObjectName("SclUnitComposition");
    int count = 0;
    for (const auto& field : units->fields) {
        if (field.evidence.node == Scl::NoNode) continue;
        if (++count > 64) { sources->addAction(QStringLiteral("原文入口预览受限（最多64项）"))->setEnabled(false); break; }
        auto label = field.label + " · " + field.explanation.left(100); label.replace('&',"&&");
        sources->addAction(label,this,[this,valid,field] { if (valid()) emit OpenEvidence(field.evidence.node,field.label+" · "+field.explanation); });
    }
    sources->setEnabled(!sources->actions().isEmpty());
    auto* revisions=menu()->addMenu(QStringLiteral("提出单位修订"));
    QSet<QString> seen;
    for(const auto& unit:units->editTargets) {
        if(!unit) continue;
        const auto key=QString::number(unit->logicalNode)+':'+unit->objectPath+':'+QString::number(unit->arrayIndex);
        if(seen.contains(key)) continue;
        seen.insert(key);
        auto label=unit->objectPath; label.replace('&',"&&");
        auto* action=revisions->addAction(label,this,[this,valid,snapshot,unit] { if(valid()) emit Revise(snapshot,unit); });
        action->setObjectName("SclReviseUnit");
    }
    revisions->setEnabled(!revisions->actions().isEmpty());
}
}
