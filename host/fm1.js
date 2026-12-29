function svg(width,height,body,size){
  return `<svg aria-hidden="true" viewBox="0 0 ${width} ${height}" style="${size?'width:'+size+'cqw':''}">${body}</svg>`;
}
function place(b,x,y,width,height){
  Object.assign(b.style,{left:x/10.6+'%',top:y/6.4+'%',width:width/10.6+'%',height:height/6.4+'%'});
}
function updateMap(){
  const mode=w.desk_mode(), saving=mode===2, page=+$('page').value, patch=!mode&&!page;
  const view=saving?'Save':mode?(w.web_wiring()?'Wiring preview':'Preset browser'):text(w.web_page_name(page));
  const lesson=w.web_recipe(0)>=0;
  const rack=w.current_rack();
  $('synth').textContent='Synth: '+text(w.rack_name(rack));
  $('mode').textContent=(rack?text(w.rack_name(rack))+' · ':'')+(lesson?'Patch recipes':patch?['Patch field','Probe','Routes'][w.web_mode(0)]:view);
  const knobs={master:'Output volume',select:saving?null:mode?'Inspect a route':patch?'Move across columns':null,
    presets:saving?'Choose a user slot':'Browse sounds',algorithm:saving?null:mode?'Filter category':'Cycle sound pages'};
  const assignments=lesson?['Browse recipes']:saving?['Move name cursor','Change character']:mode?[]:patch?['Move across rows','Next connected input','Patch · Probe · Routes','Manual wheel']:
    Array.from({length:4},(_,i)=>text(w.web_knob(i,0))+' · '+text(w.web_knob(i,1)));
  for(let k=0;k<4;k++)knobs['k'+k]=assignments[k];
  const buttons={home:mode?(w.web_wiring()?'Back to list':'Cancel'):(w.web_pending()?'Cancel wiring':'Return to filters'),
    sel:saving?'Confirm save':mode?'Load selected sound':patch?(w.web_confirm()?'Confirm change':'Choose cable end'):'Open patch field',
    patch:saving?null:mode?(w.web_wiring()?'LIST · return to sounds':'MAP · preview wiring'):patch?'Request clear all':'Open patch field',
    undo:mode?null:patch?(w.web_mode(0)===2?'Redo wiring':'Undo wiring'):'Hold for fine steps',osc:mode?null:patch?'Request cable removal':'Oscillator pages',
    env:saving?null:mode?'Patch recipes':'Envelope pages',mg:saving?null:mode||patch?'Isolate route':'Modulation and ESP'};
  if(lesson){knobs.select=knobs.algorithm=buttons.patch=buttons.mg=null;knobs.presets='Browse recipes';buttons.env=buttons.home='Back to library'}
  const play={arp:'Open preset browser',store:'Save in this tab',glo:'Open browser settings',panic:'Panic · silence',sw:'Hold switch · Space',lower:'Octave down',higher:'Octave up'};
  if(mode===1&&!lesson){buttons.osc='Choose synth only';play.arp='Restore mixed order';knobs.k0='Jump by synth'}
  if(w.desk_synths()){
    $('mode').textContent='Synths · keep current patch';
    knobs.select=knobs.presets='Browse synths';knobs.k0=knobs.algorithm=null;
    buttons.home=buttons.osc='Return to sounds';buttons.sel='Use synth only';buttons.env=buttons.mg=buttons.patch=null;
  }
  if(patch && w.web_confirm()===-2){
    buttons.sel='Remove cable';buttons.home='Keep cable';buttons.osc=buttons.undo=buttons.patch=null;
  }
  for(const [list,entries] of [['dial-map',knobs],['button-map',buttons],['play-map',play]]){
    const dl=$(list);dl.replaceChildren();
    for(const [id,action] of Object.entries(entries)){
      const b=$(id),dt=document.createElement('dt'),dd=document.createElement('dd');
      dt.textContent=b.dataset.label;dd.textContent=action||'Inactive';
      b.title=dt.textContent+': '+dd.textContent;b.setAttribute('aria-label',b.title);
      if(action)dl.append(dt,dd);
    }
  }
}
function logo(){
  const paths=['',''];
  art.logo.forEach((row,y)=>[...row].forEach((v,x)=>{
    const suffix=+(x>=40);
    if(v==='#')paths[suffix]+=`M${3*x+((6-y)>>1)+2*suffix} ${3*y}h3v3h-3Z`;
  }));
  return svg(art.logo[0].length*3+5,21,`<path fill="#fff1d2" d="${paths[0]}"/><path fill="#ffb54b" d="${paths[1]}"/>`);
}
function dial(parent,id,label,turn){
  const b=document.createElement('button');b.className='dial';b.id=id;b.title=label;b.setAttribute('aria-label',label);
  const i=$(parent).children.length, nav=parent==='navigation';
  place(b,(nav?110+i%2*110:642+i*106)-42,nav&&i>1?169:51,84,94);
  b.dataset.label=label;
  const ticks=Array.from({length:7},(_,i)=>`<path d="M42 20v4" transform="rotate(${45*i-135} 42 55)"/>`).join('');
  b.innerHTML=svg(84,94,`<text x="42" y="15">${label}</text><g class="ticks">${ticks}</g><circle cx="42" cy="55" r="27"/><path class="pointer" d="M42 36v11"/>`);
  let pointer,y,angle=0;
  function adjust(d,e){if(!d)return;angle+=d*20;b.style.setProperty('--angle',angle+'deg');turn(d,e);refresh()}
  b.onpointerdown=e=>{if(e.button||pointer!=null)return;pointer=e.pointerId;y=e.clientY;b.setPointerCapture(pointer)};
  b.onpointermove=e=>{if(pointer!==e.pointerId)return;const d=Math.trunc((y-e.clientY)/6);if(d){y-=6*d;adjust(d,e)}};
  b.onlostpointercapture=()=>{pointer=null};
  b.onwheel=e=>{e.preventDefault();adjust(-Math.sign(e.deltaY),e)};
  b.onkeydown=e=>{if(e.key.startsWith('Arrow')){e.preventDefault();adjust(['ArrowUp','ArrowRight'].includes(e.key)?1:-1,e)}};
  $(parent).append(b);
}
function master(){
  $('master').style.setProperty('--angle',(-140+2.8*$('volume').value)+'deg');
  $('master').title='Master '+$('volume').value+'%';
}
function updateDial(k,name,value){
  const b=$('k'+k), mode=w.desk_mode();
  if(mode||!+$('page').value){
    b.title=(mode===2?['Name cursor','Character']:mode?[]:['Jack row','Connected input',null,'Manual wheel'])[k]||'Inactive on this page';
    if(!mode&&k===3)b.style.setProperty('--angle',1.4*$('wheel').value+'deg');
  }else{
    b.title=name+': '+value;b.style.setProperty('--angle',(-140+280*w.web_knob_position(k))+'deg');
  }
  b.setAttribute('aria-label',`K${k+1}: ${b.title}`);
}
function closeLibrary(){w.web_recipe(-100);if(w.desk_mode())w.desk_cancel()}
function rackSettings(){
  const selector=$('rack'),canvas=$('rack-art'),status=$('rack-status');
  for(let i=0;w.rack_name(i);i++)selector.add(new Option(text(w.rack_name(i)),i));
  function preview(){
    selector.dataset.active=w.current_rack();
    screen(w.web_rack_card(+selector.value));
    canvas.getContext('2d').drawImage(face,0,0);
    screen();
    status.textContent='Playing '+text(w.rack_name(w.current_rack()))+' · '+text(w.web_rack_tip());
  }
  selector.onchange=preview;
  $('apply-rack').onclick=()=>{
    if(drag||!w.choose_rack(+selector.value)){
      status.textContent='Finish the cable or close the preset browser first.';return;
    }
    refresh();preview();msg(status.textContent);
    $('synth').focus({preventScroll:true});$('instrument').scrollIntoView({block:'nearest'});
  };
  preview();
}
function panel(){
  document.querySelector('h1').innerHTML=logo();
  $('zoom').onclick=()=>{$('zoom').textContent=$('instrument').classList.toggle('zoom')?'Stage':'Display'};
  $('settings').onclick=()=>{$('desk').open=true;$('desk').scrollIntoView()};
  for(const [i,b] of [...document.querySelectorAll('.softkeys button,.octaves button')].entries()){
    const oct=i>=12,width=oct?79:51,height=oct?31:43;
    place(b,oct?73+(i-12)*105:608+i%6*64,oct?285:181+68*Math.floor(i/6),width,height);
    b.dataset.label=b.textContent;
    b.innerHTML=svg(width,height,`<rect x="1" y="1" width="${width-2}" height="${height-2}" rx="7"/><circle class="led" cx="${width-8}" cy="8" r="1.9"/><text x="${width/2}" y="${height/2+5}">${b.dataset.label}</text>`);
  }
  const page=()=>+$('page').value;
  function library(save){closeLibrary();w.desk_open(+save);refresh();msg(save?'PRESET: slot · K1/K2: name · SEL: store in tab':'PRESET: browse · ALGO: category · K1: jump by synth · EDIT: switch synth only')}
  function select(){
    if(w.desk_mode()){
      const result=w.web_accept();
      if(result===3){show(0);msg('Playing '+text(w.rack_name(w.current_rack()))+' · Kept your patch and cables.')}
      else if(result){
        current=w.web_index();programs(current);$('name').value=text(w.web_name(current));
        if(result===1){show(0);msg('Loaded '+$('name').value)}
        else{dirtyBank=true;msg('Stored in this tab. Export the bank to keep it.')}
      }
    }else if(page())show(0);else {w.action(0);if(w.web_pending())w.web_mode(-w.web_mode(0))}
    refresh();
  }
  dial('navigation','master','MASTER',d=>{$('volume').value=+$('volume').value+d;$('volume').oninput()});master();
  $('sel').onclick=select;
  dial('navigation','select','SELECT',d=>{if(w.web_recipe(0)>=0)return;if(w.desk_synths())w.desk_browse(d);else if(w.desk_mode())w.desk_trace(d);else if(!page())w.move_focus(d,0)});
  dial('navigation','presets','PRESET',d=>{if(w.web_recipe(0)>=0)return w.web_recipe(d);if(!w.desk_mode())library(false);w.desk_browse(d)});
  dial('navigation','algorithm','ALGO',d=>{
    if(w.web_recipe(0)>=0)return;
    if(w.desk_mode())w.desk_group(d);else show(2+((page()<2?(d>0?-1:0):page()-2)+d%8+8)%8);
  });
  let fine=false;
  for(let k=0;k<4;k++)dial('physical-knobs','k'+k,'K'+(k+1),(d,e)=>{
    if(w.web_recipe(0)>=0){if(!k)w.web_recipe(d)}
    else if(w.desk_mode()===1){if(!k)w.desk_filter(d)}
    else if(w.desk_mode()){if(k<2)w.desk_edit(k?0:d,k?d:0)}
    else if(page())w.turn(k+1,d,+(fine||e.shiftKey));
    else if(k===0)w.move_focus(0,d);
    else if(k===1)w.web_step(d);
    else if(k===2)w.web_mode(d);
    else if(k===3){$('wheel').value=+$('wheel').value+d*5;manual(heldSwitch)}
  });
  $('home').onclick=()=>{
    if(w.web_recipe(0)>=0)w.web_recipe(-100);
    else if(w.desk_synths())w.desk_tab();
    else if(w.desk_mode()&&w.web_wiring())w.desk_trace(0);
    else if(w.desk_mode()){w.desk_cancel();msg('Library closed.')}
    else if(w.web_pending())w.action(2);else show(1);refresh();
  };
  $('store').onclick=()=>library(true);$('arp').onclick=()=>{
    if(w.desk_mode()===1 && !w.desk_synths() && w.web_recipe(0)<0){w.desk_all();refresh()}
    else library(false);
  };
  $('patch').onclick=()=>{
    if(w.web_recipe(0)>=0)return;
    if(w.desk_mode())w.desk_trace(0);else if(page())show(0);else if(!w.web_confirm())w.action(4);refresh();
  };
  rackSettings();
  $('synth').onclick=$('glo').onclick=()=>{$('desk').open=true;$('rack').scrollIntoView({block:'center'});$('rack').focus({preventScroll:true})};
  button($('undo'),held=>{fine=held});
  $('undo').onclick=()=>{if(!page())w.action(w.web_mode(0)===2?12:3);refresh()};
  for(const [id,base] of [['osc',2],['env',6],['mg',8]])$(id).onclick=()=>{
    if(w.desk_mode()){
      if(id==='osc'&&w.web_recipe(0)<0)w.desk_tab();
      else if(id==='env'&&!w.desk_synths())w.web_recipe(w.web_recipe(0)>=0?-100:10);
      else if(id==='mg'&&w.web_recipe(0)<0)w.desk_isolate();
    }
    else if(!page()&&id!=='env')w.action(id==='mg'?6:1);
    else show(page()===base?base+1:base);refresh();
  };
}
