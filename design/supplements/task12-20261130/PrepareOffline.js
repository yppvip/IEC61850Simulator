'use strict';
// Small deterministic compiler for utility classes actually used in Stitch exports.
// No Tailwind runtime, CDN, network font or dependency is redistributed.
const fs=require('fs'),path=require('path'),vm=require('vm');
const root=__dirname;
const spacing={px:'1px',gutter:'4px',margin:'8px','space-xs':'4px','space-sm':'8px','space-md':'12px','space-lg':'16px','space-xl':'24px'};
const unknown=new Set();
function len(v){if(v in spacing)return spacing[v];if(/^\[.*\]$/.test(v))return v.slice(1,-1).replaceAll('_',' ');if(v==='full')return '100%';if(v==='screen')return '100vh';if(v==='auto')return 'auto';if(/^-?[\d.]+$/.test(v))return `${Number(v)*4}px`;return null;}
function cssFor(c,theme){
  const base={hidden:'display:none!important',block:'display:block',inline:'display:inline','inline-block':'display:inline-block',flex:'display:flex','inline-flex':'display:inline-flex',grid:'display:grid',relative:'position:relative',absolute:'position:absolute',fixed:'position:fixed',sticky:'position:sticky','flex-col':'flex-direction:column','flex-row':'flex-direction:row','flex-wrap':'flex-wrap:wrap','flex-1':'flex:1 1 0%;min-width:0;min-height:0','flex-none':'flex:none','shrink-0':'flex-shrink:0','grow':'flex-grow:1','items-center':'align-items:center','items-start':'align-items:flex-start','items-end':'align-items:flex-end','items-stretch':'align-items:stretch','justify-between':'justify-content:space-between','justify-center':'justify-content:center','justify-end':'justify-content:flex-end','justify-start':'justify-content:flex-start','overflow-hidden':'overflow:hidden','overflow-auto':'overflow:auto','overflow-x-auto':'overflow-x:auto','overflow-y-auto':'overflow-y:auto','text-left':'text-align:left','text-center':'text-align:center','text-right':'text-align:right','font-normal':'font-weight:400','font-medium':'font-weight:500','font-semibold':'font-weight:600','font-bold':'font-weight:700','font-mono':'font-family:Consolas,monospace','whitespace-nowrap':'white-space:nowrap','whitespace-normal':'white-space:normal','whitespace-pre-wrap':'white-space:pre-wrap','break-all':'overflow-wrap:anywhere;word-break:normal','break-words':'overflow-wrap:anywhere','truncate':'overflow-wrap:anywhere;white-space:normal','cursor-pointer':'cursor:pointer','cursor-not-allowed':'cursor:not-allowed','select-none':'user-select:none','select-text':'user-select:text','pointer-events-none':'pointer-events:none','uppercase':'text-transform:uppercase','capitalize':'text-transform:capitalize',italic:'font-style:italic','leading-none':'line-height:1','leading-tight':'line-height:1.25','leading-relaxed':'line-height:1.625','tracking-wider':'letter-spacing:.05em','tracking-wide':'letter-spacing:.025em','tracking-tight':'letter-spacing:-.025em','outline-none':'outline:none','border-collapse':'border-collapse:collapse','table-fixed':'table-layout:fixed','object-contain':'object-fit:contain','antialiased':'-webkit-font-smoothing:antialiased','animate-spin':'animation:none','animate-pulse':'animation:none','shadow-none':'box-shadow:none','appearance-none':'appearance:none'};
  if(c in base)return base[c];
  if(c==='dark'||c==='group'||c==='material-symbols-outlined')return '';
  let m;
  if(m=c.match(/^(w|h|min-w|min-h|max-w|max-h|top|bottom|left|right|inset|z|gap|gap-x|gap-y|p|px|py|pt|pb|pl|pr|m|mx|my|mt|mb|ml|mr)-(.+)$/)){
    const [,k,v]=m;let value=len(v);
    if(k==='z')return `z-index:${v}`;
    if(v==='md'&&k==='max-w')value='448px';if(v==='lg'&&k==='max-w')value='512px';if(v==='xl'&&k==='max-w')value='576px';if(v==='2xl'&&k==='max-w')value='672px';
    if(/^\d+\/\d+$/.test(v)){const [a,b]=v.split('/').map(Number);value=`${a/b*100}%`;}
    if(!value)return null;
    const props={w:['width'],h:['height'],'min-w':['min-width'],'min-h':['min-height'],'max-w':['max-width'],'max-h':['max-height'],top:['top'],bottom:['bottom'],left:['left'],right:['right'],inset:['inset'],gap:['gap'],'gap-x':['column-gap'],'gap-y':['row-gap'],p:['padding'],px:['padding-left','padding-right'],py:['padding-top','padding-bottom'],pt:['padding-top'],pb:['padding-bottom'],pl:['padding-left'],pr:['padding-right'],m:['margin'],mx:['margin-left','margin-right'],my:['margin-top','margin-bottom'],mt:['margin-top'],mb:['margin-bottom'],ml:['margin-left'],mr:['margin-right']};
    return props[k].map(p=>`${p}:${value}`).join(';');
  }
  if(m=c.match(/^grid-cols-(\d+)$/))return `grid-template-columns:repeat(${m[1]},minmax(0,1fr))`;
  if(m=c.match(/^grid-cols-\[(.+)\]$/))return `grid-template-columns:${m[1].replaceAll('_',' ')}`;
  if(m=c.match(/^col-span-(\d+)$/))return `grid-column:span ${m[1]}/span ${m[1]}`;
  if(c==='col-span-full')return 'grid-column:1/-1';
  if(m=c.match(/^row-span-(\d+)$/))return `grid-row:span ${m[1]}/span ${m[1]}`;
  if(m=c.match(/^opacity-(\d+)$/))return `opacity:${Number(m[1])/100}`;
  if(m=c.match(/^rounded(?:-(.+))?$/))return `border-radius:${({full:'9999px',none:'0',sm:'2px',lg:'4px',xl:'6px','2xl':'8px'})[m[1]]||'4px'}`;
  if(m=c.match(/^border(?:-([tblrxy]))?(?:-(0|1|2|4))?$/)){const sides={t:['top'],b:['bottom'],l:['left'],r:['right'],x:['left','right'],y:['top','bottom']};return (m[1]?sides[m[1]]:['']).map(s=>`border${s?'-'+s:''}-width:${m[2]||1}px;border${s?'-'+s:''}-style:solid`).join(';');}
  if(m=c.match(/^(bg|text|border|ring|fill|stroke)-(.*)$/)){
    const [,kind,token]=m;
    if(kind==='text'&&theme.fontSize?.[token]){const f=theme.fontSize[token];return `font-size:${Array.isArray(f)?f[0]:f};line-height:${Array.isArray(f)?f[1]?.lineHeight||'1.4':'1.4'}`;}
    if(kind==='text'&&/^\[.*\]$/.test(token)&&!token.includes('#'))return `font-size:${token.slice(1,-1)}`;
    if(kind==='text'&&({xs:12,sm:13,base:14,lg:16,xl:18,'2xl':24,'3xl':30})[token])return `font-size:${({xs:12,sm:13,base:14,lg:16,xl:18,'2xl':24,'3xl':30})[token]}px`;
    const [name,alpha]=token.split('/');let color=theme.colors?.[name]||({transparent:'transparent',current:'currentColor',white:'#FFFFFF',black:'#000000'})[name];
    if(/^\[.*\]$/.test(name))color=name.slice(1,-1);
    if(!color)return null;
    if(alpha&&/^#[\da-f]{6}$/i.test(color))color+=Math.round(Number(alpha)*255/100).toString(16).padStart(2,'0');
    return `${({bg:'background-color',text:'color',border:'border-color',ring:'outline-color',fill:'fill',stroke:'stroke'})[kind]}:${color}`;
  }
  if(c.startsWith('font-'))return `font-family:${c.includes('code')||c.includes('mono')?'Consolas,monospace':"'Microsoft YaHei UI','Segoe UI',sans-serif"}`;
  if(c.startsWith('transition'))return 'transition:none';
  if(c==='ring-1'||c==='ring-2')return 'outline:2px solid #35C2E8';
  if(c==='border-t-transparent')return 'border-top-color:transparent';
  if(c==='border-none')return 'border-style:none';
  if(c==='align-top')return 'vertical-align:top';
  if(c==='leading-snug')return 'line-height:1.375';
  if(c==='outline'||c==='outline-1')return 'outline-style:solid;outline-width:1px';
  if(c==='-outline-offset-1')return 'outline-offset:-1px';
  if(c==='outline-accent-primary')return 'outline-color:#35C2E8';
  if(c==='divide-y')return '';
  if(c==='divide-border-subtle')return '';
  if(m=c.match(/^space-y-(.+)$/))return `--stack-gap:${len(m[1])||'4px'}`;
  if(c==='list-disc')return 'list-style:disc';
  return null;
}
const symbols={hub:'◇',schema:'▤',account_tree:'↧',memory:'▣',monitoring:'⌁',grid_view:'▦',settings:'☷',help:'?',help_outline:'?',ecg_heart:'⌁',arrow_back:'←',arrow_forward:'→',chevron_left:'‹',chevron_right:'›',expand_more:'⌄',expand_less:'⌃',search:'⌕',close:'×',more_horiz:'···',more_vert:'⋮',check:'✓',check_circle:'✓',error:'!',warning:'⚠',info:'i',folder:'▱',description:'▤',content_copy:'⧉',open_in_new:'↗',link:'↔',lock:'▣',lock_open:'▢',refresh:'↻',sync:'↻',download:'↓',upload:'↑',play_arrow:'▷',pause:'Ⅱ',stop:'□',add:'+',remove:'−',drag_indicator:'⠿',push_pin:'⌖',tune:'☷',filter_alt:'▽',filter_list:'☰',menu:'☰',terminal:'›_',code:'<>',data_object:'{}',schedule:'◷',history:'↶',undo:'↶',redo:'↷',visibility:'◉',visibility_off:'⊘',table_chart:'▦',list:'☰',device_hub:'◇',dns:'▣',sensors:'⌁',wifi_off:'⊘',save:'▣',delete:'×',keyboard:'⌨',language:'文',light_mode:'☼',dark_mode:'☾',check_box:'☑',check_box_outline_blank:'☐',radio_button_checked:'◉',radio_button_unchecked:'○'};
function prepare(html,id,width,height){
  let theme={};const cfg=html.match(/<script[^>]*id="tailwind-config"[^>]*>([\s\S]*?)<\/script>/);
  if(cfg){const ctx=vm.createContext({tailwind:{}});vm.runInContext(cfg[1],ctx,{timeout:1000});theme=ctx.tailwind.config?.theme?.extend||{};}
  const all=new Set([...html.matchAll(/class="([^"]*)"/g)].flatMap(m=>m[1].split(/\s+/)));
  // Runtime selection/tab classes already present in the source are covered too.
  const styles=[];
  for(const cls of all){
    const variants=cls.split(/:(?![^\[]*\])/);const c=variants.pop();const decl=cssFor(c,theme);
    if(decl===null){unknown.add(cls);continue;}if(!decl)continue;
    let selector='.'+cls.replace(/[^a-zA-Z0-9_-]/g,s=>'\\'+s);let media='';
    for(const v of variants){if(v==='hover'||v==='focus'||v==='active'||v==='disabled')selector+=':'+v;else if(v==='placeholder')selector+='::placeholder';else if(v==='dark')selector='.dark '+selector;else if(({sm:640,md:768,lg:1024,xl:1280,'2xl':1536})[v])media=`@media(min-width:${({sm:640,md:768,lg:1024,xl:1280,'2xl':1536})[v]}px)`;}
    const rule=`${selector}{${decl}}`;styles.push(media?`${media}{${rule}}`:rule);
  }
  html=html.replace(/<link\b[^>]*href="https?:[^>]*>/g,'').replace(/<script\b[^>]*src="https?:[^>]*>[\s\S]*?<\/script>/g,'').replace(/<script[^>]*id="tailwind-config"[^>]*>[\s\S]*?<\/script>/,'');
  html=html.replace(/<span([^>]*class="[^"]*material-symbols-outlined[^>]*?)>([^<]+)<\/span>/g,(_,attrs,key)=>`<span${attrs} aria-label="${key.trim()}">${symbols[key.trim()]||'·'}</span>`);
  // Remove inherited old-project metrics and unmeasured success claims.
  html=html.replace(/Redis PING 12\s*ms/gi,'Redis 健康状态：未测').replace(/RAM:\s*142\s*MB/g,'资源占用：未测').replace(/SCD 校验无致命语法警告/g,'合成示例 · 完整 XSD 未执行').replace(/实验室20190101/g,'DEMO_Project').replace(/SCL 快照 #3/g,'合成快照 DEMO-01');
  html=html.replaceAll('0 (10^0)','k (10^3)');
  if(id.startsWith('D'))html=html.replaceAll('备自投逻辑时序','跨源状态对照').replaceAll('*本卡绑定本仿真引擎，改写将实时驱动逻辑拓扑重算。','*仅更新本地演示值；不执行保护逻辑，不产生真实协议报文。').replaceAll('硬超限阻断上限','类型硬范围').replaceAll('500.00 MW (溢出拒写)','按 FLOAT32 有限值范围验证').replace(/内存占用:\s*\d+\s*MB/g,'内存占用: 未测').replaceAll('硬件级只读永久关闭','应用规则：真实设备始终只读').replaceAll('硬件级写保护永久激活，现场真实变电站设备遥控遥调通路硬闭锁。','本应用不向真实设备提供写入入口；本轮协议后台未接入。').replaceAll('已受安全硬件阻断','真实设备只读，不可写').replaceAll('硬件级防误碰阻断 (Safety Interlock)','真实设备只读规则').replaceAll('(硬件)','（真实设备）').replaceAll('硬件网关','应用只读规则').replaceAll('真实物理网卡与变电站协议栈未挂载。','真实协议后台未接入。').replaceAll('严禁捏造 "Redis 健康状态：未测"、虚假内存使用率或未授权的审批签字单号。','Redis/内存未测时显示未测；不虚构审批或验收结论。');
  const reset=`*{box-sizing:border-box;border:0 solid #26333F}html,body{margin:0;padding:0;width:${width}px;height:${height}px;overflow:hidden}body{font:13px/1.45 'Microsoft YaHei UI','Segoe UI',sans-serif}button,input,select,textarea{font:inherit;color:inherit;background:transparent}button{cursor:pointer}button:disabled{cursor:not-allowed}h1,h2,h3,h4,p,pre{margin:0}button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid #35C2E8;outline-offset:-2px}table{border-collapse:collapse}svg{display:block}td,th{overflow-wrap:anywhere;word-break:normal}pre{font-family:Consolas,monospace;white-space:pre-wrap} .material-symbols-outlined{font-family:'Segoe UI Symbol','Microsoft YaHei UI',sans-serif;display:inline-flex;align-items:center;justify-content:center;min-width:1em;line-height:1;flex-shrink:0}::-webkit-scrollbar{display:block;width:8px;height:8px}::-webkit-scrollbar-thumb{background:#35485A}::-webkit-scrollbar-track{background:#131C26}a{text-decoration:none;color:inherit}input{min-width:0}`;
  html=html.replaceAll('Unknown (deg)','Unknown').replaceAll('单位未定义 / Unknown (deg)','单位未定义 / Unknown').replaceAll('CRC32: 9A4F01A8 (一致)','DEMO-01（示意身份，未计算散列）').replaceAll('快照校验散列','快照身份').replaceAll('只读 CRC32 防篡改','快照身份示意');
  html=html.replaceAll('QThreadPool Concurrent Workers','后台任务').replaceAll('QThreadPool (非阻塞 UI 界面)','后台执行（示意）').replaceAll('QThread_0x7b4a','DEMO-TASK-01').replaceAll('线程 ID:','任务标识:').replaceAll('SCD/CID 文件本地解析、拓扑构建与 XSD 语法校核，属于真实处理。','SCD/CID 文件本地解析与关系构建属于真实处理；完整 XSD 校验未执行。').replaceAll('SCL 模式合规性检查 (Schema XSD Pass)','SCL 内部一致性检查（完整 XSD 未执行）').replaceAll('D10 / Retranslation','D14 / Language change').replaceAll('已变动：待点击应用执行 retranslateUi()','已变动：应用后更新界面语言，保留当前文档和草稿').replaceAll('仅影响新会话 / 重绘数据流','立即生效 / 当前时间显示').replaceAll('IEC 61850 BCD/UTC 纳秒时标转换显示方式。','内部时间为 UTC；只改变界面显示时区，文件原值保持原样。').replaceAll('UTC+08:00 (北京时间 / 变电站本地时间)','UTC+08:00（默认显示偏移）').replaceAll('UTC+00:00 (格林尼治标准时间 / SCL原生时标)','UTC+00:00（UTC 显示）').replaceAll('全部数据读取均为本地合成 DEMO','协议交互为本地合成 DEMO；SCL 离线分析复用真实应用服务');
  html=html.replaceAll('导出当前选定节点至 CID 单装置模型','导出当前快照的问题列表').replaceAll('需先选中IED节点','需先打开文档并完成查询').replaceAll('当前未在 SCL 表格中选中具体叶子节点','当前没有可导出的问题查询结果').replaceAll('导出当前离线分析检查报告 (PDF/CSV)','导出当前离线分析问题 (JSON/CSV)').replaceAll('Vol.ang.f','DEMO_NOT_PRESENT').replaceAll('(非法推断)','（无匹配示例）').replaceAll('系统严禁臆造非标复合字段。','未找到不表示输入非法，请核对当前快照与查阅范围。').replaceAll('检索真实相位声明 (cVal.mag)','浏览当前模型中的实际声明');
  html=html.replaceAll('Waiting for background worker (DEMO-TASK-01) to release local file handle. Working memory state has been safely reverted.','Cancellation requested. Waiting for the task to finish; the current document remains available.').replace(/Graceful interruption via <span class="mono">QThread::requestInterruption\(\)<\/span> ensures zero corruption of active SCD Document tree\./g,'Cancel stops delivery of this task. It preserves the current document and selection.');
  if(id.startsWith('D'))html=html.replaceAll('QThread_0x8f2c','DEMO-READ-01').replaceAll('会话引擎:','演示会话:').replaceAll('QThread 执行状态: IDLE (无后台写入挂起) · 严格硬件只读保护已闭锁','演示读取已停止 · 监控会话独立 · 真实设备只读').replaceAll('DEMO_IED_A (10.128.4.12:102 / MMS)','DEMO_PROFILE_A（本地脚本，不使用网络）').replace(/无法建立与 <span class="mono">10\.128\.4\.12:102<\/span> 的 ISO-COTP 关联。系统未收到真实远端链路响应，严格禁止伪造 RTT 或假连接。/g,'本地演示脚本返回连接失败；没有发送网络请求。可重试演示步骤，监控会话不受影响。').replaceAll('调整端口配置','查看演示档案').replaceAll('TCP 握手超时 (DEMO 模拟网络阻断)','连接失败（DEMO 脚本模拟超时）').replaceAll('QThread 阻塞管道安全收卷，保留已收录的 54 个已确权 DO','演示脚本暂停，保留已收录的 62/100 个示例对象').replaceAll('428 节点','100 个示例对象').replaceAll('模型结构缺少 Mandatory LN 规范，导出为 ICD 将破坏下游工具链，拒绝生成文件。','仅收录部分示例对象，不能作为完整 ICD 样例导出。').replaceAll('合法性验证 PASS','演示样例 · 完整 XSD 未执行').replaceAll('CRC32: 8A4F011B','fixture: RuntimeDemo v1').replaceAll('底层 MMS 连接因保活超时断开','本地脚本模拟读取完成后断开').replaceAll('读取成功 · 远端休眠','DEMO 完成 · 已断开');
  if(id==='D02')html=html.replaceAll('PIOC1.Op.general','DEMO_COUNTER').replaceAll('PIOC1.Op','DEMO_COUNTER').replaceAll('CSWI1.Pos.stVal','DEMO_BOOL').replaceAll('LLN0.Mod.stVal','DEMO_MODE').replaceAll('MMXU1.TotW.mag.f','DEMO_VALUE').replaceAll('MMXU1.TotW.q','DEMO_QUALITY').replaceAll('MMXU1.TotW.t','DEMO_TIME').replaceAll('ExtObj.customBlob','DEMO_UNKNOWN').replaceAll('[0 .. 255]','[-2147483648 .. 2147483647]').replaceAll('99999','2147483648').replaceAll('INT8/SCL 模型定义位宽','INT32 演示类型硬范围').replaceAll('150ms 校验: 拒绝执行','150ms 仅验证：不可提交').replaceAll('下游订阅方若未开启检修模式过滤，将引发远端告警。','选择仅为草稿，确认后才影响本地演示值。').replaceAll('3: test','2: test').replaceAll('3 (test)','2 (test)').replaceAll('额定: 100.00 MW','演示当前值: 100.00').replaceAll('软阈值告警 (+42.5%)','超过演示软阈值 120').replaceAll('当前超过主变额定 120MW 预警线','当前值超过演示软阈值 120').replaceAll('142.5 MW','142.5 demo unit').replaceAll('0x0000 (GOOD)','已提交 GOOD；草稿 invalid').replaceAll('勾选 invalid 之后，下游数据监控将立即显示为红色 BAD，且观测台趋势图将呈现虚线段。','validity 草稿为 invalid；明确应用后才更新本地 DEMO 品质。连接新鲜度独立显示。').replaceAll('invalid (有效性)','草稿 validity: invalid').replaceAll('UTC 纳秒','UTC 毫秒示例').replaceAll('2025-10-24 14:26:01.890','2026-11-30 14:26:01.890 +08:00').replaceAll('杜绝非法二进制溢出','显示类型未知原因，不允许提交').replaceAll('该值已被现场仿真脚本强制拉偏锁定','该本地演示值已被明确强制锁定');
  html=html.replaceAll('全局观测台联动通道: 就绪 (PASS)','加入观测台：DEMO 交接示例').replaceAll('仅阻塞 QTableView 界面渲染定时器，后台 QThread 套接字接收与环形缓冲区推入','仅冻结表格显示，后台 DEMO 采集与有界缓存').replaceAll('5,000 个采样切片','1,200 个显示点').replaceAll('内存占用恒定 ≤ 142 MB','全部趋势缓存初始预算 64MiB，非内存实测承诺').replaceAll('超 10 秒跨度自动采用 Min-Max 窗口抽稀，杜绝 UI 渲染卡顿。','触及显示点或缓存预算时按时间窗聚合，保留 min/max 包络并提示。').replaceAll('已分配缓存: 42 MB / 5000 条','趋势预算：1,200 点/变量 · 总 64MiB（设计初值）').replaceAll('连续播放 (50ms)','DEMO 播放 · UI ≤20Hz').replaceAll('刷新周期: 50ms','可见 UI 合并刷新 ≤20Hz').replaceAll('自动指数退避重试 (第2次)','DEMO 重连失败（第2次）· 可重试').replaceAll('自动重连。','按显式重试操作恢复演示。').replaceAll('按工程安全规约，大工程遍历仅保证前 ≥200 节点下限安全审计。','≥200 是本次已观察下界示例；分页上限与查询工作预算分别约束，不代表完整清单。').replaceAll('所有演示数据必须统一带有','演示来源必须独立显示 DEMO 标记；示例名称可使用').replaceAll('信源四态隔离：FILE / DERIVED / DEMO·SIM / DEMO·MON 100% 贯彻','来源 FILE / DERIVED / SIM · 演示标记 DEMO 独立 · LIVE 尚未接入');
  html=html.replaceAll('SCL 模型重新载入后 CRC 指纹变更：','源文件指纹变化：当前绑定须重新核对（状态示例）').replaceAll('一键兼容性重绑 (Rebind)','检查候选并重新绑定').replaceAll('观测台卡片基于类型指纹拦截非法内存解析，避免类型错乱溢出。','旧绑定暂停使用；按源指纹与稳定结构重新解析，用户显式确认后绑定，不复用旧 NodeId。').replaceAll('100% 还原','恢复已保存布局（示意）').replaceAll('QMdiArea 自动激活水平与垂直原生滚动条，支持键盘与中键平移视口。','画布内容超出可见区域时提供局部滚动；抽屉遮挡时可收起抽屉或定位目标卡片。').replaceAll('等待操作员人工裁决','供用户逐项查看，候选不会升级为唯一绑定');
  html=html.replaceAll('142 MB','未测').replaceAll('耗时校验: 150ms PASS','150ms 防抖验证 · 未提交').replaceAll('SCL 原文显式 DOI 实例绑定','SCL 模板 DO 声明（文件直接字段）').replaceAll('同名推导分支 · 独立节点','同值推导来源 · 不是第二个工程对象').replaceAll('模板层级继承展开','实际唯一模板链展开').replaceAll('4 PASS','4 段证据示例').replaceAll('合规 PASS','格式示例').replaceAll('存在 PASS','存在示例').replaceAll('已收录 PASS','声明示例').replaceAll('>PASS<','>示例<').replaceAll('符合 IEC 61850-7-2 语法层次结构。','当前支持语法的分段预期示例；不构成标准合规认证。').replaceAll('格式完全标准','格式分段示例').replaceAll('具备有效上送配置，缓冲报告控制块','声明了报告使用关系，报告控制块').replaceAll('正常绑定。','静态使用该数据集。').replaceAll('DEMO_IED_A/LD0$dsMeasBay_01','DEMO_IED_ALD0/LLN0$dsMeasBay_01').replaceAll('dsMeasBay_01 (条目 #4)','dsMeasBay_01（原始条目 #0）');
  html=html.replace(/主变容量为 180MVA[\s\S]*?保持主瓦特物理量纲严格不变。/g,'自建脱敏示例：提议将词头由 k 改为 M，用于验证提案、影响说明和验证流程。示例理由不构成真实工程改值依据，源文件保持只读。').replaceAll('禁止强制导出未经会签的配置','受控副本输出须通过既有验证门槛').replaceAll('另存受控副本需具备二次授权会签单号。','受控副本为独立功能门槛；当前仅提案，不提供原文件保存。');
  const fixes=`body{background:#0B1219;color:#E6EDF2}body>main,main{min-width:0}main{height:${height}px}main.relative{padding-top:32px;padding-bottom:24px}header.fixed{height:32px}main.relative>div{height:100%;min-height:0}main.relative>div>div:last-child{flex:1;min-height:0;height:auto} .grid>*,.flex>*{min-width:0} .text-text-muted{color:#9FB0BF} .truncate{white-space:normal!important;text-overflow:clip!important;overflow-wrap:anywhere!important} .min-h-screen{min-height:100%} [class*="space-y-"]>*+*{margin-top:var(--stack-gap,4px)} .inspector-col{width:360px!important} @media(prefers-reduced-motion:reduce){*{animation:none!important;transition:none!important}}`;
  html=html.replace('</head>',`<style>\n/* finesse · register=product · palette=Grid Cyan Industrial · type=system+mono · layout=rail+three-pane · engine=static · material=industrial · SOUL=4 SPECTACLE=1 DENSITY=9 */\n${reset}\n${styles.join('\n')}\n${fixes}\n</style></head>`);
  if(id==='B03'||id==='C07'){
    const light={'#0B1219':'#F2F5F7','#131C26':'#FFFFFF','#1A2530':'#FFFFFF','#0E1620':'#E9EEF2','#35C2E8':'#0E85A8','#E6EDF2':'#15202A','#9FB0BF':'#4C5C69','#6E8091':'#4C5C69','#26333F':'#D9E1E7','#35485A':'#B9C6D0','#FFB74A':'#A96200','#F2C744':'#84650A','#FF6B6B':'#C23A31','#7AA2FF':'#2E5FD0','#3FD9A4':'#0F8A61'};
    html=html.replace(/#[0-9a-fA-F]{6}/g,c=>light[c.toUpperCase()]||c);
  }
  return html;
}
const manifest=JSON.parse(fs.readFileSync(path.join(root,'screens.json'),'utf8'));
for(const screen of manifest){const source=fs.readFileSync(path.join(root,'raw',screen.file+'.html'),'utf8');const out=path.join(root,screen.group,screen.file+'.html');fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,prepare(source,screen.file,screen.width,screen.height));}
fs.writeFileSync(path.join(root,'offline-unknown-classes.json'),JSON.stringify([...unknown].sort(),null,2)+'\n');
console.log(JSON.stringify({prepared:manifest.length,unknown:[...unknown].sort()}));
