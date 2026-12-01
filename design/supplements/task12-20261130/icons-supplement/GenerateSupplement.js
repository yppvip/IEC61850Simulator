'use strict';
// Uses the original geometric source without executing its file-writing entry point.
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const crypto = require('crypto');
const projectSourcePath = path.resolve(__dirname, '../../../icons/GenerateIcons.js');
const sourcePath = fs.existsSync(projectSourcePath) ? projectSourcePath : path.join(__dirname, 'source/GenerateIcons.js');
const source = fs.readFileSync(sourcePath, 'utf8');
const marker = 'const OUT = __dirname;';
if (source.split(marker).length !== 2) throw new Error('Original generator entry point changed; review adapter.');
const context = vm.createContext({require, Buffer});
vm.runInContext(source.slice(0, source.indexOf(marker)) + '\nthis.api = {build, render, encodePNG, toSVG, setSize};', context);
const {build, render, encodePNG, toSVG, setSize} = context.api;
const themes = {dark: [[230,237,242],[53,194,232]], light: [[28,38,48],[14,133,168]]};
const names = {app:'app','scl-analysis':'module-scl-analysis','model-read':'module-model-read',sim:'module-ied-sim',monitor:'module-monitor',observe:'module-observe',diagnostics:'module-diagnostics',settings:'module-settings',help:'module-help'};
const sizes = [16,20,24,32,64];
const files = [];
function scaleShapes(shapes, size) {
  const k = size / 64;
  // Direct vector rasterization at target resolution. No bitmap downsampling,
  // optical geometry edits or minimum-width overrides in this first supplement.
  return shapes.map(s => {
    const r = {...s};
    for (const key of ['x','y','rw','rh','r','w','sw']) if (typeof r[key] === 'number') r[key] *= k;
    if (s.pts) r.pts = s.pts.map(p => p.map(v => v*k));
    if (s.t === 'circle') r.c = s.c.map(v => v*k);
    return r;
  });
}
function write(relative, content, metadata) {
  const target = path.join(__dirname,relative);
  fs.mkdirSync(path.dirname(target),{recursive:true});
  fs.writeFileSync(target, content);
  files.push({file:relative.replaceAll('\\','/'),...metadata,sha256:crypto.createHash('sha256').update(content).digest('hex')});
}
for (const [theme,colors] of Object.entries(themes)) {
  const shapes = build(...colors);
  for (const [key,name] of Object.entries(names)) {
    // The original writer closes every poly. Preserve the original shape's
    // explicit close flag so SVG and raster share the same intended geometry.
    let svg = toSVG(shapes[key]);
    const polys = shapes[key].filter(s => s.t === 'poly');
    let p = 0;
    svg = svg.replace(/<polygon\b[^>]*\/>/g, tag => polys[p++].close ? tag : tag.replace('<polygon','<polyline'));
    write(`${theme}/svg/${name}.svg`,svg,{theme,format:'svg',viewBox:'0 0 64 64',transparent:true});
    for (const size of sizes) {
      setSize(size);
      write(`${theme}/png/${size}/${name}.png`,encodePNG(render(scaleShapes(shapes[key],size)),size,size),{theme,format:'png',width:size,height:size,transparent:true});
    }
  }
}
const manifest = {schemaVersion:1,generatedAt:'2026-11-30',source:'design/icons/GenerateIcons.js',sourceSha256:crypto.createHash('sha256').update(source).digest('hex'),generator:'node design/supplements/task12-20261130/icons-supplement/GenerateSupplement.js',provenance:'Existing project vector geometry; no third-party icon library, font or image added. Original source has no separate license declaration; retain repository rights, do not infer a new redistribution license.',changes:['Dual theme SVG from build(N,A)','16/20/24/32/64 PNG rasterized directly from scaled vectors at 4x supersampling','Open poly uses polyline in SVG to agree with raster','No optical geometry corrections; Qt/DPI review pending','Existing app.ico unchanged'],files};
fs.writeFileSync(path.join(__dirname,'manifest.json'),JSON.stringify(manifest,null,2)+'\n');
const rows = Object.values(names).map(name=>`<tr><th>${name}</th>${sizes.map(size=>`<td><img width="${size}" height="${size}" src="THEME/png/${size}/${name}.png" alt="${name} ${size}"></td>`).join('')}<td><span class="rail"><img width="20" height="20" src="THEME/png/20/${name}.png" alt="unselected"></span><span class="rail selected"><img width="20" height="20" src="THEME/png/20/${name}.png" alt="selected"></span></td></tr>`).join('');
fs.writeFileSync(path.join(__dirname,'index.html'),`<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>Task12 A · 图标实际尺寸预览</title><style>
/* finesse · register=product · palette=Grid Cyan Industrial · type=system · layout=icon-specimen · engine=static · material=engineering · SOUL=4 SPECTACLE=1 DENSITY=9 */
*{box-sizing:border-box}body{margin:0;font:13px 'Microsoft YaHei UI','Segoe UI',sans-serif;background:#0B1219;color:#E6EDF2}section{padding:24px}section.light{background:#F2F5F7;color:#15202A}table{border-collapse:collapse}th,td{padding:8px 16px;border-bottom:1px solid #35485A;text-align:left;vertical-align:middle}img{display:inline-block;vertical-align:middle}.rail{display:inline-flex;width:48px;height:40px;align-items:center;justify-content:center;border:1px solid transparent}.selected{background:#35C2E81f;border-color:#35C2E8;border-left-width:2px}.light .selected{background:#0E85A81f;border-color:#0E85A8}p{max-width:1000px}</style><h1>Task12 A · 1:1 图标预览</h1><p>所有图标按实际像素显示，请使用浏览器100%缩放。仅机械导出，Qt小尺寸/高DPI观感待核验。选中底色和边框由宿主绘制，不在图标文件中。原app.ico保留。</p>${Object.keys(themes).map(theme=>`<section class="${theme}"><h2>${theme}</h2><table><thead><tr><th>文件名</th>${sizes.map(s=>`<th>${s}px</th>`).join('')}<th>Rail 20px · 非选中/选中</th></tr></thead><tbody>${rows.replaceAll('THEME',theme)}</tbody></table></section>`).join('')}</html>\n`);
console.log(`Generated ${files.length} icon assets; original icons and ICO unchanged.`);
