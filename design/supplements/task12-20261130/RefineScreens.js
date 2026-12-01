'use strict';
const fs=require('fs'),path=require('path'),crypto=require('crypto');
const {pathToFileURL}=require('url');
const {createRequire}=require('module');
const rq=process.env.IEC61850_DESIGN_NODE_MODULES?createRequire(path.join(process.env.IEC61850_DESIGN_NODE_MODULES,'../package.json')):require;
const {chromium}=rq('playwright');
(async()=>{
 const root=__dirname,items=JSON.parse(fs.readFileSync(path.join(root,'screens.json'),'utf8'));
 const fixture=fs.readFileSync(path.join(root,'fixtures/DEMO_Project.scd'),'utf8');
 const fixtureLines=fixture.split('\n');
 const leafLine=fixtureLines.findIndex(l=>l.includes('<BDA name="f"'))+1;
 const snippet=fixtureLines.slice(24,39).join('\n');
 const fixtureHash=crypto.createHash('sha256').update(fixture).digest('hex');
 const browser=await chromium.launch({executablePath:process.env.IEC61850_DESIGN_CHROME||'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true});
 for(const s of items){
  const file=path.join(root,s.group,s.file+'.html');
  const page=await browser.newPage({viewport:{width:s.width,height:s.height}});
  await page.route('**/*',r=>/^https?:/.test(r.request().url())?r.abort():r.continue());
  await page.goto(pathToFileURL(file).href);
  const theme=['B03','C07'].includes(s.file)?'light':'dark';
  const keys=['app','module-scl-analysis','module-model-read','module-ied-sim','module-monitor','module-observe','module-settings','module-diagnostics','module-help'];
  const icons=Object.fromEntries(keys.map(k=>[k,'data:image/svg+xml;base64,'+fs.readFileSync(path.join(root,'icons-supplement',theme,'svg',k+'.svg')).toString('base64')]));
  await page.evaluate(({s,icons,snippet,leafLine,fixtureHash})=>{
   // Restore existing project module geometry, avoiding remote icon fonts.
   const paths={'scl-analysis':'module-scl-analysis','model-read':'module-model-read','ied-simulator':'module-ied-sim','live-monitoring':'module-monitor','observation-desk':'module-observe','system-settings':'module-settings',diagnostics:'module-diagnostics',help:'module-help'};
   for(const a of document.querySelectorAll('[data-path]')){const key=paths[a.dataset.path];if(key){a.innerHTML=`<img src="${icons[key]}" width="20" height="20" alt="${a.title||key}">`;}}
   const rail=document.querySelector('.icon-rail,.rail');
   if(rail){rail.style.width='48px';rail.style.minWidth='48px';const controls=[...rail.querySelectorAll('.rail-top>.rail-btn,.rail-top>a,.rail-top>button')];const names=['app','module-scl-analysis','module-model-read','module-ied-sim','module-monitor','module-observe','module-settings'];controls.forEach((c,i)=>{if(names[i])c.innerHTML=`<img src="${icons[names[i]]}" width="20" height="20" alt="${names[i]}">`;});}
   for(const e of document.querySelectorAll('.material-symbols-outlined')){if(/^[a-z_]+$/.test(e.textContent.trim())){e.setAttribute('aria-label',e.textContent.trim());e.textContent='◫';}}
   // All SCL examples use one actual local synthetic byte snapshot.
   const textWalker=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);
   while(textWalker.nextNode()){
    const n=textWalker.currentNode;if(['SCRIPT','STYLE'].includes(n.parentElement.tagName))continue;
    n.textContent=n.textContent.replaceAll('SCD_DEMO_2025.scd','DEMO_Project.scd').replaceAll('SCD_DEMO_2025','DEMO_Project').replaceAll('Line 1420',`Line ${leafLine}`).replaceAll('快照防篡改检验','同一设计样本快照').replaceAll('无 (非快速跳闸通道)','当前示例未声明；业务用途未推断').replaceAll('DA 项为 IEC 61850-7-3 标准内联结构展开，文件未单独重写','属性来自实际唯一模板链；实例未单独声明，回到同链模板标签').replaceAll('DEMO_IED_A/LD0/MMXU1.TotW.mag.f','DEMO_IED_ALD0/MMXU1.TotW.mag.f');
   }
   for(const input of document.querySelectorAll('input'))if(input.value==='DEMO_IED_A/LD0/MMXU1.TotW.mag.f')input.setAttribute('value','DEMO_IED_ALD0/MMXU1.TotW.mag.f');
   if(s.file==='B-INSPECTOR'){
    const code=document.querySelector('.code-body');if(code){code.textContent=snippet;code.style.lineHeight='18px';code.style.whiteSpace='pre';code.style.overflow='auto';}
    const gutter=document.querySelector('.gutter');if(gutter){gutter.textContent=Array.from({length:15},(_,i)=>i+25).join('\n');gutter.style.whiteSpace='pre';gutter.style.lineHeight='18px';}
    for(const e of document.querySelectorAll('.prop-val'))if(e.textContent.includes('未计算散列')){e.textContent='SHA-256 '+fixtureHash;e.style.overflowWrap='anywhere';}
    const note=document.createElement('p');note.textContent=`原文来自随包 DEMO_Project.scd；f 标签起始行 ${leafLine}。仅为设计样本，完整 XSD 未执行。`;note.style.cssText='font-size:11px;color:#9FB0BF;margin-top:8px';code?.parentElement.parentElement.append(note);
   }
   if(s.file==='B04'){
    document.querySelectorAll('.mono').forEach(e=>{if(e.textContent.includes('i : INT32'))e.textContent='仅 f 在当前类型链中声明';});
   }
   if(s.file==='B05'){
    const rows=document.querySelectorAll('.table-evidence tbody tr');const mapping=rows[2];
    if(mapping)mapping.innerHTML='<td><strong>3. 映射分段 (Mapping)</strong></td><td>DERIVED · 唯一链示例</td><td>来自同一合成快照：Domain=DEMO_IED_ALD0，FC=MX，叶属性 mag.f。在线实例未验证。</td><td style="overflow-wrap:anywhere;font-family:Consolas,monospace">MMXU1$MX$TotW$mag$f</td>';
    const variant=document.createElement('div');variant.textContent='独立状态示例：省略 LD 的 MMXU1.TotW.mag.f 在两个合成 LDevice 中各有候选，保持未确定，不自动导航。受限查询 ≥200 仅为已观察下界。';variant.style.cssText='padding:10px;border:1px solid #F2C744;background:#131C26;color:#F2C744;font-size:12px;line-height:1.5';document.querySelector('.grid-container')?.append(variant);
   }
   if(s.file==='D02'){
    const select=document.querySelector('select');if(select)select.innerHTML='<option value="0">0: off（演示枚举）</option><option value="1" selected>1: on（当前已提交）</option><option value="2">2: test（草稿示例）</option>';
    for(const e of document.querySelectorAll('button.btn-disabled')){e.disabled=true;e.setAttribute('aria-disabled','true');}
   }
   if(s.file==='C03'){
    document.querySelectorAll('.progress-labels').forEach(e=>{e.innerHTML='<span>正在处理当前阶段 · 总工作量未知</span><span>不确定进度 / Indeterminate</span>';});
    document.querySelectorAll('.progress-bar-fill').forEach(e=>{e.style.width='32%';e.style.opacity='.5';e.setAttribute('aria-label','不确定进度示意，不代表32%');});
    const w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);while(w.nextNode()){const n=w.currentNode;if(['SCRIPT','STYLE'].includes(n.parentElement.tagName))continue;n.textContent=n.textContent.replace('(142 MB)','（示例状态，非实测性能）').replace('~18 MB','未测').replace('已收录:','演示已收录:').replace('正在高速处理中','处理中（状态示例）').replace('优雅线程中断 (requestInterruption)','已请求取消，等待任务结束');}
   }
   if(s.file==='C02'){
    const strip=document.createElement('div');strip.textContent='搜索中… 可取消 / Searching · 无匹配 / No matches · 受限：≥200 已观察下界 / Limited lower bound';strip.style.cssText='position:fixed;bottom:24px;left:48px;right:0;min-height:24px;padding:4px 12px;background:#131C26;color:#9FB0BF;font-size:11px;border-top:1px solid #26333F';document.body.append(strip);
   }
   if(['D04','D07'].includes(s.file)){
    const canv=document.querySelector('.mdi-area,.mdi-canvas,.canvas-area,.canvas-viewport');
    if(canv){canv.style.overflow='auto';canv.setAttribute('aria-label','观测画布，子窗口限于此区域');}
    for(const e of document.querySelectorAll('.mdi-window'))e.setAttribute('data-source','LOCAL DEMO');
    const note=document.createElement('div');note.textContent='DEMO 曲线为独立归一化布局示意 · 时间窗 10s · 示例采样 50ms，UI ≤20Hz · 超预算保留 min/max · 共享游标不表示物理同步';note.style.cssText='position:fixed;bottom:24px;left:48px;right:0;padding:4px 10px;background:#131C26;border-top:1px solid #26333F;font-size:11px;color:#9FB0BF;z-index:90';document.body.append(note);
   }
   if(s.file==='D07'){
    const drawer=document.querySelector('.drawer-overlay');const card=document.querySelector('.mdi-window');if(card)card.tabIndex=0;
    const close=drawer?.querySelector('button');if(close){close.id='observation-drawer-close';const js=document.createElement('script');js.textContent=`(()=>{const d=document.querySelector('.drawer-overlay'),c=document.querySelector('.mdi-window');function hide(){d.style.display='none';c?.focus({preventScroll:true})}document.getElementById('observation-drawer-close').addEventListener('click',hide);document.addEventListener('keydown',e=>{if(e.key==='Escape')hide()})})();`;document.body.append(js);}
   }
   if(['B01','B02','B03'].includes(s.file)){
    const en=s.file==='B03';
    const head=document.querySelector('header.fixed');
    if(head)head.innerHTML=`<div style="display:flex;align-items:center;gap:12px;min-width:0"><button aria-label="${en?'Back':'后退'}">←</button><button aria-label="${en?'Forward':'前进'}">→</button><span style="font:12px Consolas,monospace">DEMO_Project.scd / DEMO_IED_A / LD0 / MMXU1</span><span style="color:var(--unused,#9FB0BF)">FILE · ${en?'Read-only snapshot':'只读快照'}</span></div><label style="display:flex;align-items:center;gap:8px;font-size:12px">${en?'Whole project':'整个工程'}<input aria-label="${en?'Search whole project':'搜索整个工程'}" placeholder="${en?'Search project':'搜索工程'}" style="border:1px solid #35485A;padding:3px 8px;width:180px"><button aria-label="${en?'Command palette':'命令面板'}">Ctrl+K</button></label>`;
    const walker=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);
    while(walker.nextNode()){
     const n=walker.currentNode;if(['SCRIPT','STYLE'].includes(n.parentElement.tagName))continue;
     n.textContent=n.textContent.replace(/DEMO_IED_A\/MEAS_BAY_LD0\/MMXU1\.PhV\.phsA\.cVal\.mag\.f/g,'DEMO_IED_A/MEASUREMENT_BAY_LONG_NAME_LD0/MMXU1.TotW.mag.f').replace(/WYE/g,'MV');
    }
    if(s.file==='B02'){
     const rows=[...document.querySelectorAll('tbody tr')];rows.slice(2).forEach(r=>r.remove());
     if(rows[1]){rows[1].dataset.row='long-totw';const cells=rows[1].querySelectorAll('td');cells[0].textContent='DEMO_IED_A/MEASUREMENT_BAY_LONG_NAME_LD0/MMXU1.TotW.mag.f';cells[1].textContent='用于验证长引用换行的独立逻辑装置实例；沿用合成 DEMO_MMXU 类型声明。';cells[2].textContent='MV';cells[3].textContent='MX';cells[4].textContent='W';}
     const th=document.querySelector('th');if(th)th.style.width='230px';
     const table=document.querySelector('table');table.tabIndex=0;table.setAttribute('aria-label','信号列表，完整值可按原始字段复制');
     const row=rows[0];if(row)row.style.height='auto';
     document.querySelectorAll('[class*="h-[26px]"]').forEach(e=>{e.style.height='auto';e.style.minHeight='26px';});
     document.querySelectorAll('td').forEach(e=>{e.style.paddingTop='5px';e.style.paddingBottom='5px';e.style.whiteSpace='normal';});
     const counts=[...document.querySelectorAll('span')].filter(e=>e.textContent==='共 6 项');counts.forEach(e=>e.textContent='本页 2 项 · 合成示例');
     const runtime=document.createElement('script');runtime.textContent=`(()=>{const t=document.querySelector('table'),d=document.getElementById('inspector-drawer'),b=document.getElementById('close-drawer-btn');function restore(){if(d.classList.contains('hidden'))t.focus({preventScroll:true})}b.addEventListener('click',restore);document.addEventListener('keydown',e=>{if(e.key==='Escape')restore()})})();`;document.body.append(runtime);
    }
   }
   document.title=s.title;
   document.documentElement.lang=['B03','C07'].includes(s.file)?'en':'zh-CN';
   document.querySelectorAll('[autofocus]').forEach(e=>e.removeAttribute('autofocus'));
  },{s,icons,snippet,leafLine,fixtureHash});
  fs.writeFileSync(file,'<!DOCTYPE html>\n'+await page.content());
  await page.close();
 }
 await browser.close();console.log(`Refined ${items.length} offline screens.`);
})().catch(e=>{console.error(e);process.exitCode=1;});
