'use strict';
const $=id=>document.getElementById(id),drawing=$('drawing'),message=$('message'),stage=$('stage'),tools=$('nodeTools'),editor=$('nodeEditor'),hint=$('hint'),wire=$('wire'),ports=Array.from(document.querySelectorAll('.port'));
let pending=null,busy=false,serial=0,currentSvg='',lastSource='',currentTheme='',scale=1,x=0,y=0,width=1,height=1,drag=null,revision=0,selected='',connecting='',editing='',viewReady=false,wireDrag=false,moved=false,focusNew=false;
const post=value=>window.chrome.webview.postMessage(value),nodeById=id=>Array.from(drawing.querySelectorAll('[data-nodepad-id]')).find(n=>n.dataset.nodepadId===id);
const nodeText=node=>(node.querySelector('.nodeLabel')?.innerText||node.querySelector('.label')?.textContent||node.dataset.nodepadId).trim();
function applyMermaidTheme(themeName){
  const dark=themeName==='dark';
  const next=dark?'dark':'light';
  if(currentTheme===next)return false;
  currentTheme=next;
  document.body.dataset.theme=next;
  mermaid.initialize({
    startOnLoad:false,securityLevel:'strict',suppressErrorRendering:true,maxTextSize:100000,maxEdges:1500,theme:'base',
    fontFamily:'Microsoft YaHei UI, sans-serif',flowchart:{htmlLabels:true,useMaxWidth:false,curve:'basis',padding:14},
    themeVariables:dark
      ?{darkMode:false,background:'#0d0f13',mainBkg:'#161d26',nodeBkg:'#161d26',primaryColor:'#161d26',nodeBorder:'#3f8268',primaryBorderColor:'#3f8268',primaryTextColor:'#eaf0f6',textColor:'#dce3ec',lineColor:'#6e8094',secondaryColor:'#1b202c',tertiaryColor:'#221e18',edgeLabelBackground:'#12161d',clusterBkg:'#131720',clusterBorder:'#2d3544',fontSize:'15px'}
      :{darkMode:false,background:'#f8fbf9',mainBkg:'#f2f8f5',nodeBkg:'#f2f8f5',primaryColor:'#f2f8f5',nodeBorder:'#7ea692',primaryBorderColor:'#7ea692',primaryTextColor:'#1c3528',textColor:'#24382e',lineColor:'#607d6e',secondaryColor:'#eff4fb',tertiaryColor:'#fbf6eb',edgeLabelBackground:'#f9fbfa',clusterBkg:'#f2f6f4',clusterBorder:'#c8d8cf',fontSize:'15px'}
  });
  return true;
}
applyMermaidTheme('light');
function ui(){post({type:'uiState',revision,selected,connecting,editorOpen:!!editing,editing,scale,x,y});}
function hintText(text){hint.hidden=!text;hint.textContent=text;}
function positionCard(card,left,top){card.style.left=Math.max(8,Math.min(innerWidth-card.offsetWidth-8,left))+'px';card.style.top=Math.max(8,Math.min(innerHeight-card.offsetHeight-8,top))+'px';}
function overlays(){
  const node=nodeById(selected);tools.hidden=!node||!!editing||!!connecting;ports.forEach(p=>p.hidden=!node||!!editing||!!connecting);
  if(!node)return;const box=node.getBoundingClientRect();$('selectedLabel').textContent=nodeText(node).replace(/\s+/g,' ');$('selectedLabel').title=nodeText(node);
  if(!tools.hidden)positionCard(tools,box.left+box.width/2-tools.offsetWidth/2,box.top-tools.offsetHeight-15);
  const points={top:[box.left+box.width/2,box.top],right:[box.right,box.top+box.height/2],bottom:[box.left+box.width/2,box.bottom],left:[box.left,box.top+box.height/2]};
  for(const port of ports){const p=points[port.dataset.port];port.style.left=(p[0]-6)+'px';port.style.top=(p[1]-6)+'px';}
}
function transform(){const svg=drawing.querySelector('svg');if(svg){svg.style.width=(width*scale)+'px';svg.style.height=(height*scale)+'px';}drawing.style.transform=`translate(${Math.round(x)}px,${Math.round(y)}px)`;$('zoomBadge').textContent=Math.round(scale*100)+'%';overlays();}
function fit(){if(!currentSvg)return;scale=Math.min(1.5,Math.max(.03,Math.min((innerWidth-50)/width,(innerHeight-70)/height)));x=(innerWidth-width*scale)/2;y=(innerHeight-height*scale)/2;viewReady=true;transform();ui();}
function zoom(factor,cx=innerWidth/2,cy=innerHeight/2){const next=Math.min(8,Math.max(.02,scale*factor));x=cx-(cx-x)*next/scale;y=cy-(cy-y)*next/scale;scale=next;transform();ui();}
function select(id,notify=true){
  selected=nodeById(id)?id:'';for(const n of drawing.querySelectorAll('.nodepad-selected'))n.classList.remove('nodepad-selected');nodeById(selected)?.classList.add('nodepad-selected');overlays();if(notify&&selected)post({type:'selectNode',revision,id:selected});ui();
}
function cancel(){editing='';editor.hidden=true;connecting='';wireDrag=false;wire.setAttribute('d','');document.body.classList.remove('connecting');for(const n of drawing.querySelectorAll('.nodepad-target'))n.classList.remove('nodepad-target');hintText('');overlays();ui();}
function openEditor(mode){
  const node=nodeById(selected);if(!node)return;cancel();editing=mode;editor.hidden=false;$('editorTitle').textContent=mode==='append'?'添加后续节点':'编辑节点文字';$('nodeText').value=mode==='append'?'新节点':nodeText(node);
  const box=node.getBoundingClientRect();positionCard(editor,box.left+box.width/2-editor.offsetWidth/2,box.bottom+14);overlays();$('nodeText').focus();$('nodeText').select();ui();
}
function action(name,extra={}){post({type:'flowAction',action:name,revision,id:selected,...extra});}
function saveEdit(){if(!editing)return;const mode=editing,text=$('nodeText').value;focusNew=mode==='append';cancel();action(mode==='append'?'append':'rename',{text});}
function beginConnect(){if(!nodeById(selected))return;cancel();connecting=selected;document.body.classList.add('connecting');hintText('点击目标节点完成连线 · Esc 取消');overlays();ui();}
function connectTo(id){if(!connecting||!nodeById(id)||id===connecting)return;const from=connecting;cancel();selected=from;action('connect',{target:id});}
function drawWire(clientX,clientY){const node=nodeById(connecting);if(!node)return;const b=node.getBoundingClientRect(),sx=b.left+b.width/2,sy=b.top+b.height/2;wire.setAttribute('d',`M ${sx} ${sy} Q ${sx} ${clientY} ${clientX} ${clientY}`);for(const n of drawing.querySelectorAll('.nodepad-target'))n.classList.remove('nodepad-target');const target=document.elementFromPoint(clientX,clientY)?.closest('[data-nodepad-id]');if(target&&target.dataset.nodepadId!==connecting)target.classList.add('nodepad-target');}
async function render(){
 if(busy||!pending)return;busy=true;
 while(pending){
  const request=pending;pending=null;
  if(request.theme)applyMermaidTheme(request.theme);
  const silentTheme=!!request.silentTheme;
  const oldNode=nodeById(selected),oldBox=oldNode?.getBoundingClientRect(),oldIds=Array.from(drawing.querySelectorAll('[data-nodepad-id]'),n=>n.dataset.nodepadId);
  if(!silentTheme){cancel();revision=request.revision;}
  lastSource=request.source||'';currentSvg='';drawing.replaceChildren();message.className='';
  if(!lastSource.trim()){selected='';overlays();message.textContent='在左侧编辑 Mermaid 源码，图形会自动更新。';if(!silentTheme)post({type:'result',revision,ok:true,nodes:0,nodeIds:[],scale});continue;}
  if(!silentTheme)message.textContent='正在绘制…';
  try{
   const result=await mermaid.render('nodepadDiagram'+(++serial),lastSource);if(pending)continue;drawing.innerHTML=result.svg;const svg=drawing.querySelector('svg'),box=svg.viewBox.baseVal;width=Math.max(1,box.width);height=Math.max(1,box.height);svg.setAttribute('width',String(width));svg.setAttribute('height',String(height));
   const nodeIds=[];for(const n of svg.querySelectorAll('.node')){const match=n.id.match(/^(?:nodepadDiagram[0-9]+-)?flowchart-(.*)-[0-9]+$/);if(match){n.dataset.nodepadId=match[1];nodeIds.push(match[1]);}}
   currentSvg=new XMLSerializer().serializeToString(svg);message.textContent='';
   if(!viewReady)fit();else{transform();const fresh=nodeById(selected);if(oldBox&&fresh){const freshBox=fresh.getBoundingClientRect();x+=oldBox.left+oldBox.width/2-freshBox.left-freshBox.width/2;y+=oldBox.top+oldBox.height/2-freshBox.top-freshBox.height/2;transform();}}
   if(focusNew){const id=nodeIds.find(id=>!oldIds.includes(id));if(id){selected=id;const b=nodeById(id).getBoundingClientRect();x+=innerWidth/2-b.left-b.width/2;y+=innerHeight/2-b.top-b.height/2;transform();}focusNew=false;}
   select(selected,false);
   if(!silentTheme)post({type:'result',revision,ok:true,nodeIds,nodes:svg.querySelectorAll('.node').length,edges:svg.querySelectorAll('.flowchart-link').length,width,height,scale,x,y});
  }catch(error){selected='';drawing.replaceChildren();overlays();message.className='error';message.textContent=String(error.message||error);if(!silentTheme)post({type:'result',revision,ok:false,error:message.textContent});}
 }
 busy=false;
}
window.chrome.webview.addEventListener('message',event=>{
 const command=event.data;
 if(command.type==='render'){pending=command;render();}
 else if(command.type==='setTheme'){if(applyMermaidTheme(command.id)&&lastSource.trim()){pending={source:lastSource,revision,silentTheme:true};render();}}
 else if(command.type==='resetView'){cancel();selected='';viewReady=false;}
 else if(command.type==='selectNode'){const n=nodeById(command.id);if(n)n.dispatchEvent(new MouseEvent('click',{bubbles:true}));}
 else if(command.type==='editNode'||command.type==='appendNode'){if(command.id)select(command.id);openEditor(command.type==='appendNode'?'append':'rename');}
 else if(command.type==='connectMode'){if(command.id)select(command.id);beginConnect();}
 else if(command.type==='setEditorText'){$('nodeText').value=command.id;}
 else if(command.type==='saveEdit')saveEdit();
 else if(command.type==='cancel')cancel();
 else if(command.type==='undo'||command.type==='redo')action(command.type);
 else if(command.type==='fit')fit();else if(command.type==='in')zoom(1.25);else if(command.type==='out')zoom(.8);
 else if(command.type==='export'&&currentSvg)post({type:'svg',svg:currentSvg});
});
$('editNode').onclick=()=>openEditor('rename');$('appendNode').onclick=()=>openEditor('append');$('connectNode').onclick=beginConnect;$('saveEdit').onclick=saveEdit;$('cancelEdit').onclick=cancel;
stage.addEventListener('click',event=>{if(editing||moved){moved=false;return;}const n=event.target.closest('[data-nodepad-id]');if(connecting){if(n)connectTo(n.dataset.nodepadId);return;}select(n?.dataset.nodepadId||'');});
stage.addEventListener('dblclick',event=>{const n=event.target.closest('[data-nodepad-id]');if(n&&!connecting&&!editing){event.preventDefault();select(n.dataset.nodepadId);openEditor('rename');}});
stage.addEventListener('wheel',event=>{if(editing)return;event.preventDefault();zoom(event.deltaY<0?1.15:1/1.15,event.clientX,event.clientY);},{passive:false});
stage.addEventListener('pointerdown',event=>{if(event.button!==0||editing||connecting||event.target.closest('.node'))return;drag={x:event.clientX,y:event.clientY,ox:x,oy:y};moved=false;stage.setPointerCapture(event.pointerId);});
window.addEventListener('pointermove',event=>{if(connecting)drawWire(event.clientX,event.clientY);if(!drag)return;if(Math.hypot(event.clientX-drag.x,event.clientY-drag.y)>3)moved=true;x=drag.ox+event.clientX-drag.x;y=drag.oy+event.clientY-drag.y;transform();});
window.addEventListener('pointerup',event=>{if(wireDrag){const n=document.elementFromPoint(event.clientX,event.clientY)?.closest('[data-nodepad-id]');wireDrag=false;if(n)connectTo(n.dataset.nodepadId);}drag=null;});
window.addEventListener('pointercancel',()=>{drag=null;cancel();});
for(const port of ports)port.addEventListener('pointerdown',event=>{event.preventDefault();event.stopPropagation();beginConnect();wireDrag=true;drawWire(event.clientX,event.clientY);});
window.addEventListener('keydown',event=>{if(event.key==='Escape'){event.preventDefault();cancel();}else if(editing&&event.key==='Enter'&&(event.ctrlKey||event.metaKey)){event.preventDefault();saveEdit();}else if(!editing&&event.key==='F2'){event.preventDefault();openEditor('rename');}else if(!editing&&(event.ctrlKey||event.metaKey)&&event.key.toLowerCase()==='z'){event.preventDefault();action(event.shiftKey?'redo':'undo');}});
window.addEventListener('resize',()=>{if(viewReady){transform();if(editing){const node=nodeById(selected);if(node){const b=node.getBoundingClientRect();positionCard(editor,b.left,b.bottom+14);}}}});
window.addEventListener('error',event=>post({type:'result',revision,ok:false,error:event.message}));post({type:'ready'});
