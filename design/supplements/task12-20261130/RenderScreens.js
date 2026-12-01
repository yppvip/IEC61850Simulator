'use strict';
// IEC61850_DESIGN_NODE_MODULES may point at the bundled workspace dependencies.
const fs=require('fs'),path=require('path');
const {pathToFileURL}=require('url');
const {createRequire}=require('module');
const runtimeRequire=process.env.IEC61850_DESIGN_NODE_MODULES?createRequire(path.join(process.env.IEC61850_DESIGN_NODE_MODULES,'../package.json')):require;
const {chromium}=runtimeRequire('playwright');
(async()=>{
 const root=__dirname;
 const screens=JSON.parse(fs.readFileSync(path.join(root,'screens.json'),'utf8'));
 const browser=await chromium.launch({executablePath:process.env.IEC61850_DESIGN_CHROME||'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true});
 const audit=[];
 for(const s of screens){
  const page=await browser.newPage({viewport:{width:s.width,height:s.height},deviceScaleFactor:1});
  const network=[],errors=[];
  await page.route('**/*',route=>{if(/^https?:/.test(route.request().url())){network.push(route.request().url());return route.abort();}return route.continue();});
  page.on('pageerror',e=>errors.push(String(e)));
  await page.goto(pathToFileURL(path.join(root,s.group,s.file+'.html')).href);
  const info=await page.evaluate(()=>({body:[document.body.scrollWidth,document.body.scrollHeight],viewport:[innerWidth,innerHeight],textLength:document.body.innerText.length,externalRefs:[...document.querySelectorAll('[src],[href]')].map(e=>e.getAttribute('src')||e.getAttribute('href')).filter(v=>/^https?:/.test(v)),unresolvedSymbols:[...document.querySelectorAll('.material-symbols-outlined')].filter(e=>/^[a-z_]+$/.test(e.textContent.trim())).length}));
  await page.screenshot({path:path.join(root,s.group,s.file+'.png')});
  audit.push({file:s.file,width:s.width,height:s.height,...info,network,errors});
  await page.close();
 }
 await browser.close();
 fs.writeFileSync(path.join(root,'render-audit.json'),JSON.stringify(audit,null,2)+'\n');
 console.log(JSON.stringify(audit));
})().catch(e=>{console.error(e);process.exitCode=1;});
