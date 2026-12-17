// Renderiza a spec do Compact para SVG — verificacao visual sem Figma.
//
// ATENCAO: este e' um SEGUNDO renderer, independente do que corre no
// Figma. Ja divergiu duas vezes (o offset do rodape e a guarda de
// largura), e nesses casos a verificacao deixou de valer o que o plugin
// desenha. REGRA: qualquer correccao de geometria feita em
// figma_layout_renderer.js tem de ser reflectida aqui na mesma leva.
//
//   node tools/figma_plugin/render_svg.js tools/figma_plugin/code.js out.svg
const fs = require('fs');
const code = fs.readFileSync(process.argv[2], 'utf8');
const m = code.match(/const RAW = JSON\.parse\('(\[.*?\])'\);/s);
const RAW = JSON.parse(m[1]);
const mC = code.match(/const C = JSON\.parse\('(\{.*?\})'\);/s);
const C = JSON.parse(mC[1]);
const mN = code.match(/const NEXUS = JSON\.parse\('(\{.*?\})'\);/s);
const NEXUS = JSON.parse(mN[1]);

function esc(s) { return String(s).replace(/&/g,'&').replace(/</g,'<').replace(/>/g,'>'); }
function rect(x,y,w,h,fill,rx) {
  return `<rect x="${x}" y="${y}" width="${Math.max(0,w)}" height="${Math.max(0,h)}" fill="${fill||'none'}"${rx?` rx="${rx}"`:''}/>`;
}
function text(x,y,s,size,fill,anchor,bold,family) {
  return `<text x="${x}" y="${y}" font-size="${size}" fill="${fill}" text-anchor="${anchor||'start'}" font-family="${family||'Inter, sans-serif'}"${bold?' font-weight="700"':''}>${esc(s)}</text>`;
}

const out = [];
let oy = 40;
for (const screen of RAW) {
  if (screen.mode !== 'compact') continue;
  const pal = NEXUS;
  const ox = 40;
  out.push(`<g transform="translate(${ox},${oy})">`);
  out.push(rect(0,0,screen.width,screen.height,pal.background));
  for (const sec of screen.sections) {
    const r = sec.rect;
    if (sec.kind==='bar') {
      out.push(rect(r.x,r.y,r.w,r.h,pal.panelRaised));
      const nav = sec.children.filter(c=>c.label);
      const hw = sec.children.find(c=>c.hardware);
      const modes = sec.children.find(c=>c.viewModes);
      const clock = sec.children.find(c=>c.clock);
      const infoW=52+10, clockW=clock?88:0, modesW=modes?modes.viewModes.length*68:0, pillW=hw?Math.max(170,hw.hardware.length*6.6+44):0;
      let rx=r.w-16-infoW-clockW-modesW-pillW;
      // navW adaptativo, IGUAL ao renderer do Figma: a 1024px a largura fixa
      // de 104px fazia MENU bater nos modos de visualizacao.
      let x = r.x+130;
      const navW = nav.length ? Math.max(56, Math.min(104, (rx - x - 8)/nav.length)) : 0;
      nav.forEach((c,i)=>out.push(text(x+i*navW, r.y+r.h/2+4, c.label, 12, pal.textSecondary,'start',true)));
      x += nav.length*navW;
      if (hw) { out.push(rect(rx, r.y+r.h/2-12, pillW, 24, pal.background,12)); out.push(text(rx+22, r.y+r.h/2+4, hw.hardware, 10, pal.hardware)); rx+=pillW; }
      if (modes) { modes.viewModes.forEach((m,i)=>out.push(text(rx+i*68+29, r.y+r.h/2+4, m, 11, pal.textTertiary,'middle'))); rx+=modesW; }
      if (clock) { out.push(text(rx+clockW-12, r.y+r.h/2+4, clock.clock, 12, pal.textSecondary,'end')); rx+=clockW; }
      out.push(rect(rx, r.y+r.h/2-11, 52, 22, pal.background,3));
      out.push(text(rx+26, r.y+r.h/2+4, 'INFO', 10, pal.textSecondary,'middle',true));
    }
    if (sec.kind==='status') {
      out.push(rect(r.x,r.y,r.w,r.h,pal.panel));
      let x=r.x+16;
      for (const c of sec.children) {
        out.push(text(x, r.y+r.h/2+3, c.label, 10, pal.textTertiary)); x+=84;
        out.push(text(x, r.y+r.h/2+3, c.value, 11, pal.textPrimary,'start',true)); x+=84;
        if (c.progress!=null) { const pw=Math.max(80,r.w*0.18); out.push(rect(x,r.y+r.h/2-3,pw,6,pal.separator,3)); out.push(rect(x,r.y+r.h/2-3,pw*c.progress,6,pal.accent,3)); x+=pw+16; }
      }
    }
    if (sec.kind==='wave') {
      for (const child of sec.children) {
        const cr=child.rect;
        out.push(rect(r.x+cr.x, r.y+cr.y, cr.w, cr.h, pal.canvas));
        // onda determinista
        for (let i=0;i<30;i++){ const bw=(cr.w/30)*0.62; const bx=r.x+cr.x+(i+0.5)*(cr.w/30)-bw/2; const seed=Math.sin((i+1)*12.9898)*43758.5453; const frac=seed-Math.floor(seed); const bh=Math.max(2,(cr.h/3)*(0.35+frac*0.9)); out.push(rect(bx, r.y+cr.y+cr.h/2-bh/2, bw, bh, child.colour,1)); }
        const ph=r.x+cr.x+cr.w*0.335;
        out.push(rect(ph, r.y+cr.y, 2, cr.h, pal.playhead));
        out.push(rect(ph-5, r.y+cr.y, 12, 10, pal.playhead));
        if (child.info) {
          const ix=r.x+cr.x-176;
          out.push(text(ix+12, r.y+cr.y+18, child.info.deck, 12, pal.textPrimary,'start',true));
          out.push(text(ix+12, r.y+cr.y+38, child.info.source, 10, pal.textTertiary));
          out.push(text(ix+12, r.y+cr.y+56, child.info.key, 11, pal.textSecondary,'start',true));
          out.push(text(ix+12, r.y+cr.y+74, child.info.bars, 10, pal.textTertiary));
        }
      }
    }
    if (sec.kind==='fxcolumn') {
      out.push(rect(r.x,r.y,r.w,r.h,pal.panel));
      // Passo proporcional a altura — igual ao renderer do Figma. Com passo
      // fixo de 50px, a 1024x600 os ultimos itens caem fora da coluna.
      const n=sec.children.length, step=(r.h-20)/Math.max(1,n);
      const vs=Math.min(15,Math.max(11,step-20));
      let y=r.y+10;
      for (const c of sec.children) {
        out.push(text(r.x+12, y, c.label, 10, pal.textTertiary));
        const vy=y+step-vs+1; /* +1: o valor nao pode comecar acima do fim do rotulo */
        out.push(text(r.x+12, vy, c.value, vs, c.active?pal.active:pal.textPrimary,'start',true));
        y+=step;
      }
    }
    if (sec.kind==='fxband') {
      out.push(rect(r.x,r.y,r.w,r.h,pal.panelRaised));
      const colorFx=sec.children.find(c=>c.effects), beatFx=sec.children.find(c=>c.beatFx), pad=sec.children.find(c=>c.divisions);
      const padW=pad?Math.min(r.w*0.34, 8*56+24):0;
      const fxW=(r.w-padW-24)/2;
      const draw=(child,x0,w)=>{ if(!child)return; const list=child.effects||child.beatFx; /* sem piso de 52: encolhe com o ecra, senao BEAT FX e COLOR FX sobrepoem-se a 1024px */ const bw=(w-12)/list.length;
        out.push(text(x0, r.y+14, child.title, 9, pal.textTertiary));
        list.forEach((e,i)=>{ const on=e===child.active; out.push(rect(x0+i*bw, r.y+20, bw-5, r.h-28, on?pal.active:pal.background,3)); out.push(text(x0+i*bw+(bw-5)/2, r.y+20+(r.h-28)/2+3, e, 9, on?'#FFFFFF':pal.textSecondary,'middle',on)); }); };
      draw(beatFx, r.x+12, fxW); draw(colorFx, r.x+12+fxW, fxW);
      if (pad) { const px0=r.w-padW; const sw=(padW-12)/pad.divisions.length;
        out.push(text(r.x+px0, r.y+14, 'X-PAD', 9, pal.textTertiary));
        pad.divisions.forEach((d,i)=>{ const on=d===pad.active; out.push(rect(r.x+px0+i*sw, r.y+20, sw-4, r.h-28, on?pal.active:pal.background,3)); out.push(text(r.x+px0+i*sw+(sw-4)/2, r.y+20+(r.h-28)/2+3, d, 9, on?'#FFFFFF':pal.textSecondary,'middle',on)); }); }
    }
    if (sec.kind==='deckfooter') {
      out.push(rect(r.x, r.y-6, r.w, 2, pal.divider));
      for (const child of sec.children) {
        const cr=child.rect, meta=child.meta;
        out.push(rect(r.x+cr.x, r.y+cr.y, cr.w, cr.h, pal.canvas));
        const num=child.id==='deck1'?'1':'2';
        out.push(text(r.x+cr.x+14, r.y+cr.y+24, 'DECK', 10, pal.textTertiary));
        out.push(`<circle cx="${r.x+cr.x+68}" cy="${r.y+cr.y+26}" r="16" fill="${pal.active}"/>`);
        out.push(text(r.x+cr.x+68, r.y+cr.y+31, num, 16, '#FFFFFF','middle',true));
        // Titulo truncado ao espaco LIVRE antes da key — igual ao renderer
        // do Figma. Sem isto o nome longo bate na key (medido: ox=21).
        const tX=r.x+cr.x+94, keyX=r.x+cr.x+Math.round(cr.w*0.40);
        const tW=Math.max(80, keyX-tX-12);
        const mc=Math.max(6, Math.floor(tW/(16*0.55)));
        const ttl=meta.title.length>mc ? meta.title.slice(0,Math.max(1,mc-1))+'\u2026' : meta.title;
        out.push(text(tX, r.y+cr.y+20, ttl, 16, pal.textPrimary,'start',true));
        out.push(text(r.x+cr.x+cr.w*0.40, r.y+cr.y+22, meta.key, 13, pal.textSecondary,'start',true));
        out.push(text(r.x+cr.x+cr.w*0.40, r.y+cr.y+40, meta.artist, 11, pal.textSecondary));
        out.push(text(r.x+cr.x+14, r.y+cr.y+66, 'TRACK '+meta.trackNo, 10, pal.textTertiary));
        out.push(text(r.x+cr.x+14, r.y+cr.y+82, meta.status, 10, pal.textSecondary));
        // Guarda de largura, IGUAL a do renderer do Figma: com deck estreito
        // (1024x600 -> cr.w=512) o HOT CUE colide com a coluna BPM/TEMPO.
        // Se os dois renderers divergirem, a verificacao deixa de valer o
        // que o plugin desenha.
        // Guarda de largura, IGUAL a do renderer do Figma. Deck estreito
        // (1024x600, cr.w=512): a coluna BPM/TEMPO/REMAIN comeca em
        // cr.w-346=156, por isso os rotulos vao para a linha y=90.
        if (cr.w >= 700) {
          out.push(text(r.x+cr.x+140, r.y+cr.y+66, 'QUANTIZE', 10, pal.active,'start',true));
          out.push(text(r.x+cr.x+240, r.y+cr.y+66, 'A.HOT CUE', 10, pal.textSecondary));
          out.push(text(r.x+cr.x+340, r.y+cr.y+66, 'AUTO CUE', 10, pal.textSecondary));
        }
        // Deck estreito: sem rotulos de estado (ver o renderer do Figma —
        // 8px de espaco vertical nao cabem num texto de 10px).
        const bpmW=74, tempoW=68, remainW=190;
        const bpmX=r.x+cr.x+cr.w-bpmW-14, tempoX=bpmX-tempoW-10, remainX=tempoX-remainW;
        out.push(rect(bpmX, r.y+cr.y+10, bpmW, 26, pal.active,3));
        out.push(text(bpmX+bpmW/2, r.y+cr.y+27, meta.bpm, 13, '#FFFFFF','middle',true));
        out.push(text(tempoX+tempoW, r.y+cr.y+58, 'TEMPO', 9, pal.textTertiary,'end'));
        out.push(text(tempoX+tempoW, r.y+cr.y+74, meta.tempo, 14, pal.textSecondary,'end',true));
        out.push(text(remainX+remainW-10, r.y+cr.y+58, 'REMAIN / TIME', 9, pal.textTertiary,'end'));
        out.push(text(remainX+remainW-10, r.y+cr.y+84, meta.remain, 24, pal.textPrimary,'end',true));
        const waveY=r.y+cr.y+104, waveH=Math.max(24,cr.h-104-22);
        for (let i=0;i<40;i++){ const bw=(cr.w-28)/40*0.62; const bx=r.x+cr.x+14+(i+0.5)*(cr.w-28)/40-bw/2; const seed=Math.sin((i+1)*12.9898)*43758.5453; const frac=seed-Math.floor(seed); const bh=Math.max(2,(waveH/3)*(0.35+frac*0.9)); out.push(rect(bx, waveY+waveH/2-bh/2, bw, bh, pal.wave,1)); }
        const cc=['#E51E1F','#3499BF','#2E841C','#625B34','#6A609C','#E5641E'];
        const pos=[0.06,0.22,0.38,0.55,0.72,0.88];
        pos.forEach((p,i)=>{ const cx=r.x+cr.x+14+(cr.w-28)*p; out.push(rect(cx, waveY, 2, waveH, cc[i])); out.push(text(cx+4, waveY-2, 'ABCDEF'[i], 9, cc[i],'middle',true)); });
        const segs=[cc[0],cc[2],pal.accent,cc[4],cc[3],pal.accent,cc[2],cc[0]];
        const sw=(cr.w-28)/segs.length;
        segs.forEach((col,i)=>out.push(rect(r.x+cr.x+14+i*sw, waveY+waveH+4, sw-2, 10, col)));
      }
    }
    if (sec.kind==='browse') {
      out.push(rect(r.x,r.y,r.w,r.h,pal.background));
      for (const child of sec.children) {
        const cr=child.rect;
        if (child.id==='browseCategories') {
          out.push(rect(r.x+cr.x, r.y+cr.y, cr.w, cr.h, pal.panel));
          const step=Math.max(14,Math.min(22,(cr.h-20)/child.items.length));
          child.items.forEach((label,i)=>out.push(text(r.x+cr.x+16, r.y+cr.y+24+i*step, label, 11, i===0?pal.accent:pal.textSecondary,'start',i===0)));
        } else {
          out.push(text(r.x+cr.x+16, r.y+cr.y+18, child.breadcrumb, 12, pal.textSecondary,'start',true));
          out.push(rect(r.x+cr.x+cr.w-150, r.y+cr.y+6, 60, 22, pal.panelRaised,3));
          out.push(text(r.x+cr.x+cr.w-120, r.y+cr.y+20, child.source, 10, pal.textSecondary,'middle'));
          out.push(rect(r.x+cr.x+cr.w-84, r.y+cr.y+6, 68, 22, pal.panelRaised,3));
          out.push(text(r.x+cr.x+cr.w-50, r.y+cr.y+20, 'CLOSE', 10, pal.textSecondary,'middle'));
          let ax=r.x+cr.x+16;
          (child.actions||[]).forEach(a=>{ const aw=a.length*6.6+24; out.push(rect(ax, r.y+cr.y+34, aw, 22, pal.panelRaised,3)); out.push(text(ax+aw/2, r.y+cr.y+48, a, 9, pal.textSecondary,'middle')); ax+=aw+8; });
          const cols=child.columns||[]; const colW=(cr.w-32)/cols.length;
          cols.forEach((c,i)=>out.push(text(r.x+cr.x+16+i*colW, r.y+cr.y+72, c, 9, pal.textTertiary,'start',true)));
          // Pitch minimo de 18px (igual ao renderer do Figma): com 9 linhas
          // em 203px o pitch era 11,9px e as linhas colavam.
          const minPitch=18, availH=cr.h-78;
          const nRows=Math.max(3, Math.min(child.rows, Math.floor(availH/minPitch)));
          const rowH=availH/nRows;
          for (let i=0;i<nRows;i++){ const y=r.y+cr.y+78+i*rowH;
            if(i%2===0) out.push(rect(r.x+cr.x, y, cr.w, rowH, pal.panel));
            out.push(`<circle cx="${r.x+cr.x+22}" cy="${y+rowH/2}" r="4" fill="${pal.accent}"/>`);
            out.push(text(r.x+cr.x+34, y+rowH/2+4, 'Track '+(i+1), 11, pal.textPrimary));
            out.push(text(r.x+cr.x+16+colW, y+rowH/2+4, 'Artist '+(i+1), 11, pal.textSecondary));
            out.push(text(r.x+cr.x+16+colW*3, y+rowH/2+4, '8A', 11, pal.textSecondary));
            out.push(text(r.x+cr.x+16+colW*4, y+rowH/2+4, '128.0', 11, pal.active));
            out.push(text(r.x+cr.x+16+colW*5, y+rowH/2+4, '3:40', 11, pal.textSecondary));
            for(let s=0;s<5;s++) out.push(text(r.x+cr.x+16+colW*6+s*12, y+rowH/2+4, s<4?'★':'☆', 9, pal.active,'middle'));
            out.push(rect(r.x+cr.x+cr.w-132, y+rowH/2-8, 26, 16, pal.panelRaised,2));
            out.push(text(r.x+cr.x+cr.w-119, y+rowH/2+4, '▶', 8, pal.textSecondary,'middle'));
            out.push(text(r.x+cr.x+cr.w-87, y+rowH/2+4, '+TAG', 8, pal.textSecondary,'middle'));
            out.push(rect(r.x+cr.x+cr.w-64, y+rowH/2-8, 26, 16, pal.panelRaised,2));
            out.push(text(r.x+cr.x+cr.w-51, y+rowH/2+4, '1', 9, pal.textSecondary,'middle'));
            out.push(rect(r.x+cr.x+cr.w-34, y+rowH/2-8, 26, 16, pal.panelRaised,2));
            out.push(text(r.x+cr.x+cr.w-21, y+rowH/2+4, '2', 9, pal.textSecondary,'middle'));
          }
        }
      }
    }
  }
  out.push('</g>');
  oy += screen.height + 40;
}

const W=1600, H=oy + 20;
const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}"><rect width="100%" height="100%" fill="#333333"/><text x="40" y="26" fill="#fff" font-size="18" font-family="sans-serif">djdeck Compact — anatomia Nexus (SVG de verificacao)</text>${out.join('')}</svg>`;
fs.writeFileSync(process.argv[3], svg);
console.log('SVG escrito:', process.argv[3]);

