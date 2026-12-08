// Builds a single sRGB atlas for the Marevo modular character UVs.
// node surface.cjs <team-assets> <extracted-base-meshes> <output-directory>
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const bundled = path.join(os.homedir(), '.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules');
const sharp = require(require.resolve('sharp', {paths: [__dirname, process.cwd(), bundled]}));
const size = 512;
const materials = [
  // name, local colour, shadow, lit edge, manufacturing finish
  ['leather','#87553c','#533f38','#bf8762','leather'],
  ['strap','#af7548','#654936','#dda374','strap'],
  ['edge','#b9ac8e','#776e60','#eee2b8','hardware'],
  ['rubber','#303b42','#202c32','#53616a','rubber'],
  ['steel','#788994','#495b68','#c1ccca','steel'],
  ['scuff','#bf8059','#865c48','#f0b37b','paint'],
  ['bag','#545f4a','#35463e','#8b9973','pouch'],
  ['web','#969463','#666d51','#c6bd83','web'],
  ['green','#768668','#475b51','#9ca88a','shell'],
  ['khaki','#aeab78','#76805e','#d0ca99','flap'],
  ['green_dark','#425950','#2d403d','#6d8269','carrier'],
  ['cloth','#4a6168','#30444a','#788787','fabric'],
  ['metal_dark','#4b6170','#2f424f','#8497a0','steel'],
  ['visor','#437a83','#263e4d','#a1d1cb','glass'],
  ['tape','#c4ad78','#867956','#ded2a0','wrap'],
  ['seam','#5f6359','#3a4945','#899183','web'],
];
const clamp = (x,lo=0,hi=1) => Math.min(hi,Math.max(lo,x));
const mix = (a,b,t) => a.map((v,i)=>v+(b[i]-v)*t);
const rgb = str => str.match(/[a-f0-9]{2}/gi).map(s=>parseInt(s,16));
const pathEl = (d,fill,opacity=1) => `<path d="${d}" fill="${fill}" opacity="${opacity}"/>`;
const line = (d,c,w,opacity=1,extra='') => `<path d="${d}" stroke="${c}" stroke-width="${w}" fill="none" stroke-linecap="round" stroke-linejoin="round" opacity="${opacity}" ${extra}/>`;
function materialSvg([name,base,shade,light,finish]) {
  let s = `<rect width="128" height="128" fill="${base}"/>`;
  // Low frequencies first. The model samples 12..116, retaining a filtering gutter.
  s+=pathEl('M0 0H128V23L82 39 15 44 0 59Z',light,.13);
  s+=pathEl('M0 112L39 108 68 98 99 100 128 79V128H0Z',shade,.23);
  const stitch = (d,op=.72) => line(d,light,1.15,op,'stroke-dasharray="3.1 3.8"');
  const rivet = (x,y) => `<circle cx="${x}" cy="${y+1}" r="2.9" fill="${shade}"/><circle cx="${x}" cy="${y}" r="2.2" fill="${light}"/><path d="M${x-1} ${y+.6}l2 -1" stroke="${shade}" stroke-width="1"/>`;
  if(['steel','shell','paint'].includes(finish)){
    s+=pathEl('M0 15L86 0H128V9L64 25 0 29Z',light,.2);
    s+=pathEl('M0 78L23 71 59 66 81 57 128 44V52L75 65 43 75Z',light,.075);
    s+=line('M16 19L25 17 42 17M77 107L92 103 98 103M112 51L115 40',light,1.5,.65);
    s+=line('M19 93l8 -3m41 -68 6 -1m18 61 5 -2',shade,1,.6);
    if(finish==='steel') {s+=rivet(21,27)+rivet(108,96);}
    if(finish==='paint'){s+=pathEl('M21 19l17 -3 -12 7 -6 1z M100 98l8 -3 -4 5 -9 3z',light,.78);}
  } else if (['strap','web','leather','flap','pouch','carrier','fabric','wrap'].includes(finish)){
    if(['strap','web','wrap'].includes(finish)){
      s+=line('M18 0V128M110 0V128',shade,4,.72)+line('M20 0V128M108 0V128',light,1,.5);
      s+=stitch('M24 0V128M104 0V128',.6);
      if(finish==='wrap')s+=line('M-3 42L131 15M-3 86L131 59M-3 130L131 103',shade,3,.42);
      if(finish==='web')for(let y=13;y<118;y+=8)s+=line(`M31 ${y}h66`,light,.7,.17);
    }
    if(['pouch','flap','leather','carrier'].includes(finish)){
      s+=line('M17 16L18 102Q19 110 29 111L99 111Q108 110 109 100L111 17',shade,3.8,.78);
      s+=stitch('M23 18L24 100Q25 105 33 105H97Q102 105 103 99L105 18');
    }
    if(finish==='pouch') {
      s+=pathEl('M9 10L119 10 114 43 94 52 35 50 13 39Z',light,.24);
      s+=line('M16 40L38 49 90 49 111 42',shade,3)+stitch('M16 36L40 44H89L111 38');
      s+=pathEl('M55 43H72L71 67 62 70 55 65Z',shade,.92)+rivet(63,60);
    }
    if(finish==='flap')s+=pathEl('M14 30L113 18 105 30 43 41Z',light,.22);
    if(finish==='carrier')s+=line('M23 66H105M25 86H102',shade,4,.65)+line('M23 63H105M25 83H102',light,1.9,.56);
    if(finish==='leather'||finish==='fabric') {
      s+=pathEl('M0 64L45 56 65 58 47 60 19 75Z',shade,.22);
      s+=pathEl('M64 87L96 78 110 70 101 82 80 87Z',light,.23);
    }
  } else if(finish==='hardware'){
    s+=pathEl('M0 0H128L100 26 27 25 22 103 0 128Z',light,.64);
    s+=line('M15 111L108 109 113 20',shade,6,.86)+rivet(63,62);
  } else if(finish==='rubber'){
    s+=line('M12 30Q64 18 117 28M12 98Q65 108 117 97',shade,3,.57);
  } else if(finish==='glass'){
    s+=pathEl('M0 0H128V27L0 92Z',shade,.54);
    s+=pathEl('M0 75L113 16H128L10 81Z',light,.68);
    s+=pathEl('M15 90L123 32 125 35 28 91Z',light,.27);
    s+=line('M15 22Q65 12 111 19',light,2.4,.85);
  }
  return `<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128">${s}</svg>`;
}
function readMesh(filename) {
  const vertices=[],faces=[];
  for (const line of fs.readFileSync(filename,'utf8').split(/\r?\n/)){
    if(line.startsWith('v '))vertices.push(line.slice(2).split(/\s+/).slice(0,3).map(Number));
    if(line.startsWith('f ')){
      const values=line.slice(2).split(/\s+/).map(Number);
      faces.push({xyz:values.slice(0,3).map(i=>vertices[i]),uv:values.slice(3,9)});
    }
  }
  if(!faces.length)throw Error('Missing UV faces: '+filename);
  return faces;
}
function sourceLuminance(color){return (.26*color[0]+.59*color[1]+.15*color[2])/255;}
const colors = Object.fromEntries(Object.entries({
  oil:'#26353b',denim:'#546d77',denimLit:'#849299',pants:'#555c5b',rust:'#ad6946',khaki:'#899171',
  jacket:'#68775f',shadow:'#354843',trouser:'#666f5e',boot:'#504640',boot3:'#444c46',sole:'#28333a',
  rim:'#a58a69',web:'#929273',patch:'#b18c5a',seam:'#34464b',fold:'#85918a'
}).map(([k,v])=>[k,rgb(v)]));
function garment(tier,slot,x,y,z,lum){
  const a=Math.abs(x),front=y<0;
  const T2=tier===2;
  const tone=clamp((lum-.13)/.60);
  let c;
  if(slot==='Torso') {
    c=mix(T2?colors.oil:colors.shadow,T2?colors.denim:colors.jacket,.43+.57*tone);
    if(a>.23){
      const cuff=a>.65 && a<.762;
      if(cuff)c=mix(T2?colors.oil:colors.shadow,T2?colors.denim:colors.trouser,.19);
      if(a>.765)c=colors.oil;
      const seamAt=1.38-.12*(a-.27);
      if(a>.31&&a<.65&&Math.abs(z-seamAt)<.003)c=mix(c,T2?colors.denimLit:colors.khaki,.55);
      if(a>.39&&a<.61){
        const height=1.364-z+(front?1:-1)*.075*y;
        const ridge=.044*Math.sin((a-.40)*18);
        if(Math.abs(height-ridge)<.005)c=mix(c,T2?colors.denimLit:colors.khaki,.34);
        else if(Math.abs(height-ridge-.011)<.008)c=mix(c,colors.seam,.39);
      }
      if(T2 && x<-.365 && x>-.434){
        c=mix(colors.rust,colors.patch,clamp((z-1.30)*3)*.65);
        if(Math.abs(x+.374)<.004||Math.abs(x+.426)<.004)c=colors.boot;
      }
    }else{
      if(z<1.035)c=mix(c,colors.sole,.55);
      if(front && a<.010)c=mix(c,colors.sole,.65);
    }
  } else {
    c=mix(T2?colors.oil:colors.shadow,T2?colors.pants:colors.trouser,.39+.61*tone);
    if(z<.248){
      c=mix(T2?colors.boot:colors.boot3,colors.sole,.2+.43*(1-tone));
      if(z<.063)c=colors.sole;
      if(z>.218)c=mix(c,T2?colors.rim:colors.web,.52);
      if(front && z>.10 && z<.21 && Math.abs(a-.16)<.045){
        let seam=(z+.24*Math.abs(a-.16))%.031;
        if(seam<.006)c=mix(c,T2?colors.rim:colors.web,.55);
      }
    }else{
      const contour=.147+.011*Math.sin(z*12);
      if(a>contour+.052 && a<contour+.058)c=mix(c,colors.sole,.50);
      const bend=z+.36*(a-.145);
      if(front && ((bend>.390&&bend<.400)||(bend>.560&&bend<.570)))c=mix(c,T2?colors.denimLit:colors.khaki,.32);
    }
  }
  return c.map(v=>clamp(v*(.83+.28*tone),0,255));
}
function skinColor(x,y,z,color){
  // Keep the shipped character's painted eyes, brows and UV alignment.
  let c=color.slice();
  if(y<-.078 && z<1.68 && (c[0]>1.13*c[2]) && c[0]>76){
    const jaw=clamp((1.604-z)*17)*clamp((.112-Math.abs(x))*24);
    c=mix(c,[99,73,64],jaw*.33);
    if(y<-.101 && Math.abs(x)<.03){
      const mouth=1.570+.003*Math.cos(x*85);
      const softness=clamp(1-Math.abs(z-mouth)/.004)*clamp(1-(Math.abs(x)/.031)**4);
      c=mix(c,[91,54,49],softness*.90);
    }
  }
  return c;
}
function paintIslands(buffer,source,faces,paint,mask){
  for(const {xyz,uv} of faces){
    const X=[uv[0],uv[2],uv[4]].map(v=>v*size-.5);
    const Y=[uv[1],uv[3],uv[5]].map(v=>(1-v)*size-.5);
    const det=(Y[1]-Y[2])*(X[0]-X[2])+(X[2]-X[1])*(Y[0]-Y[2]);
    if(Math.abs(det)<.001)continue;
    for(let j=Math.max(0,Math.ceil(Math.min(...Y)));j<=Math.min(size-1,Math.floor(Math.max(...Y)));j++){
      for(let i=Math.max(0,Math.ceil(Math.min(...X)));i<=Math.min(size-1,Math.floor(Math.max(...X)));i++){
        const l=((Y[1]-Y[2])*(i-X[2])+(X[2]-X[1])*(j-Y[2]))/det;
        const m=((Y[2]-Y[0])*(i-X[2])+(X[0]-X[2])*(j-Y[2]))/det;
        const n=1-l-m;
        if(Math.min(l,m,n)<-.000001)continue;
        const p=xyz[0].map((v,k)=>l*v+m*xyz[1][k]+n*xyz[2][k]);
        const idx=j*size+i,off=idx*3;
        const color=paint(...p,[source[off],source[off+1],source[off+2]]);
        for(let k=0;k<3;k++)buffer[off+k]=Math.round(color[k]);
        mask[idx]=1;
      }
    }
  }
}
function dilate(buf,mask,steps){
  for(let pass=0;pass<steps;pass++){
    const old=mask.slice();
    for(let y=1;y<size-1;y++)for(let x=1;x<size-1;x++){
      const i=y*size+x;
      if(old[i])continue;
      for(const d of [-size,-1,1,size]){
        if(old[i+d]){buf.copy(buf,3*i,3*(i+d),3*(i+d)+3);mask[i]=1;break;}
      }
    }
  }
}
async function main(){
  const [assets,meshDir,out]=process.argv.slice(2);
  if(!assets||!meshDir||!out)throw Error('Usage: node surface.cjs <team-assets> <base .mesh directory> <out>');
  fs.mkdirSync(out,{recursive:true});
  const raw={width:size,height:size,channels:3};
  async function source(file){return sharp(path.join(assets,file)).resize(size,size,{fit:'fill'}).removeAlpha().toColourspace('srgb').raw().toBuffer();}
  const base=await source('armor_t1_tripo/T_ArmorT1Tripo_D.png');
  const skin=await source('hero_tripo/T_HeroTripo_D.png');
  const mesh=name=>readMesh(path.join(meshDir,name+'.mesh'));
  const skinPainted=Buffer.from(skin),skinMask=new Uint8Array(size*size);
  paintIslands(skinPainted,skin,mesh('SK_Cloth_T0_Head'),skinColor,skinMask);
  dilate(skinPainted,skinMask,3);
  const image=[{input:skinPainted,raw,left:0,top:0}];
  const sources={Torso:mesh('SK_Armor_T1_Torso'),Legs:mesh('SK_Armor_T1_Legs')};
  for(const tier of [2,3]){
    const tex=Buffer.alloc(size*size*3);const mask=new Uint8Array(size*size);
    // Islands have colour padding on all sides for bilinear filtering and mipmaps.
    for(let i=0;i<tex.length;i++)tex[i]=(tier===2?colors.pants:colors.trouser)[i%3];
    for(const slot of Object.keys(sources))paintIslands(tex,base,sources[slot],(x,y,z,c)=>garment(tier,slot,x,y,z,sourceLuminance(c)),mask);
    dilate(tex,mask,7);
    image.push({input:tex,raw,left:tier===2?512:0,top:tier===2?0:512});
  }
  for(const [i,material] of materials.entries())image.push({input:Buffer.from(materialSvg(material)),left:512+(i%4)*128,top:512+Math.floor(i/4)*128});
  await sharp({create:{width:1024,height:1024,channels:3,background:'#29373a'}}).composite(image).removeAlpha().png().toFile(path.join(out,'T_FieldGear.png'));
  const map=materials.map(([name,color,shade,edge,finish],i)=>({name,x:512+i%4*128,y:512+Math.floor(i/4)*128,pixels:128,color,shade,edge,finish}));
  fs.writeFileSync(path.join(out,'material-map.json'),JSON.stringify({width:1024,height:1024,coordinates:'pixels, top left; local UV inset 12px',materials:map},null,2));
}
main().catch(e=>{console.error(e);process.exitCode=1;});
