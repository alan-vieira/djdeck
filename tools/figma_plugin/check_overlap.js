// Mede sobreposicoes de texto no SVG RESPEITANDO a ordem de pintura:
// um texto debaixo de um rect opaco pintado DEPOIS esta escondido — e'
// o caso do browse, que tapa o rodape dos decks de proposito.
//
//   node tools/figma_plugin/check_overlap.js tools/figma_plugin/compact.svg
//
// Sai 0 se nao houver sobreposicoes visiveis.
const fs=require('fs');
const svg=fs.readFileSync(process.argv[2],'utf8');
const groups=[...svg.matchAll(/<g transform=\"translate\(([\d.]+),([\d.]+)\)\">([\s\S]*?)<\/g>/g)];
let total=0;
for (let gi=0; gi<groups.length; gi++) {
  const body=groups[gi][3];
  const els=[];
  // um regex que apanha rect E text na ordem em que aparecem
  const re=/<rect x=\"([-\d.]+)\" y=\"([-\d.]+)\" width=\"([\d.]+)\" height=\"([\d.]+)\"(?: fill=\"([^\"]+)\")?[^>]*\/>|<text x=\"([-\d.]+)\" y=\"([-\d.]+)\" font-size=\"([\d.]+)\"[^>]*text-anchor=\"(\w+)\"[^>]*>([^<]*)<\/text>/g;
  let m;
  while ((m=re.exec(body))) {
    if (m[1]!==undefined) {
      els.push({t:'r',x:+m[1],y:+m[2],w:+m[3],h:+m[4],fill:m[5]||'none'});
    } else {
      const x=+m[6],y=+m[7],size=+m[8],anchor=m[9],s=m[10];
      const w=s.length*size*0.55;
      const x0=anchor==='end'?x-w:anchor==='middle'?x-w/2:x;
      els.push({t:'t',s,x0,x1:x0+w,y0:y-size,y1:y+size*0.25});
    }
  }
  const visiveis=[];
  for (let i=0;i<els.length;i++) {
    const e=els[i];
    if (e.t!=='t') continue;
    let coberto=false;
    for (let k=i+1;k<els.length;k++) {
      const o=els[k];
      if (o.t!=='r') continue;
      if (o.fill==='none'||o.w<10||o.h<10) continue;
      if (e.x0>=o.x-1&&e.x1<=o.x+o.w+1&&e.y0>=o.y-1&&e.y1<=o.y+o.h+1){coberto=true;break;}
    }
    if (!coberto) visiveis.push(e);
  }
  let hits=0;
  for(let i=0;i<visiveis.length;i++) for(let j=i+1;j<visiveis.length;j++){
    const a=visiveis[i],b=visiveis[j];
    const ox=Math.min(a.x1,b.x1)-Math.max(a.x0,b.x0);
    const oyy=Math.min(a.y1,b.y1)-Math.max(a.y0,b.y0);
    if(ox>1&&oyy>1){hits++; if(hits<=6) console.log('  ecra'+gi+': '+JSON.stringify(a.s)+' <-> '+JSON.stringify(b.s)+' ox='+ox.toFixed(0)+' oy='+oyy.toFixed(0));}
  }
  console.log('ecra '+gi+': '+visiveis.length+' textos visiveis, '+hits+' sobreposicoes');
  total+=hits;
}
console.log(total===0?'\nTODOS LIMPOS':'\nTOTAL: '+total);

