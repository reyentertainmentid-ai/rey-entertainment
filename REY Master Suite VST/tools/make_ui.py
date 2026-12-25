import sys,re
src=open(sys.argv[1],encoding='utf-8').read(); out=sys.argv[2]
bridge=open(__import__('os').path.join(__import__('os').path.dirname(__file__),'bridge.js'),encoding='utf-8').read()
def cut(s,a,b,rep='',incl_b=False):
    i=s.index(a); j=s.index(b,i)+(len(b) if incl_b else 0); return s[:i]+rep+s[j:]
s=src
# meta/seo
s=re.sub(r'<script type="application/ld\+json">.*?</script>\n','',s,flags=re.S)
s=re.sub(r'<(meta property="og:|meta name="twitter:|link rel="canonical)[^>]*>\n','',s)
s=re.sub(r'<title>.*?</title>','<title>REY Master Suite VST</title>',s)
s=re.sub(r'  <a class="rey-home".*?</script>\n','',s,flags=re.S)
# transport
s=cut(s,'  <div class="tr">','</header>','  <div class="tr"><span id="plug">VST3 PLUGIN</span></div>\n')
# engine blocks
s=cut(s,'/* ---- Mesin efek','/* ---- Pintu tunggal',bridge+'\n')
s=cut(s,'const td = new Float32Array(4096)','/* ---- Util tampilan','')
s=s.replace('const M = Object.fromEntries(MODS.map(m => [m.id, m]));\n','const M = Object.fromEntries(MODS.map(m => [m.id, m]));\n',1)
# M must exist before bridge: move M definition up
s=s.replace('const M = Object.fromEntries(MODS.map(m => [m.id, m]));\n','',1)
s=s.replace('/* ---- Jembatan ke plugin','const M = Object.fromEntries(MODS.map(m => [m.id, m]));\n/* ---- Jembatan ke plugin',1)
# modules
s=s.replace("MODS.forEach(m => { m.v = {};","const IMPL = ['gate', 'eq', 'deess', 'comp', 'mb', 'sat', 'air', 'chorus', 'imager', 'delay', 'lim']; /* modul yang sudah punya mesin C++ */\nMODS.forEach(m => { if (!m.meter && !IMPL.includes(m.id)) m.soon = true; });\nMODS.forEach(m => { m.v = {};",1)
s=cut(s,'/* ---- Loudness (ITU-R','function choice(','function loudPanel() {}\n')
# frame
s=s.replace("  lkUpdate();\n","",1)
s=cut(s,"  if (buf) { const p = pos();","  $('#fn')","")
s=re.sub(r"  \$\('#fn'\)\.textContent = buf.*?\n","  $('#fn').textContent = base; $('#es').textContent = 'LIVE'; $('#es').classList.add('live');\n",s,count=1)
# loudness dock stub
s=cut(s,'/* ---- Kolom kanan: Loudness selalu terlihat','show(\'eq\'); frame();',"/* ---- Kolom kanan: meter loudness (segera hadir di plugin) ---- */\n$('#lpan').innerHTML = '<div class=\"mh\"><div><small>MASTER METER</small><h2>Loudness</h2></div></div><p class=\"hint\">Meter LUFS segera hadir di plugin.</p>'; const lview = {draw() {}};\n")
s=s.replace('Muat audio (atau tarik file ke halaman), nyalakan modul, lalu Download hasil.','Plugin aktif. Nyalakan modul (ON) dan atur parameter; suara diolah di mixer FL Studio.').replace('Belum ada audio','REY Master Suite').replace('STANDBY','LIVE')
# midi script + divs
i=s.index('</script>',s.index('show(\'eq\'); frame();'))+len('</script>')
j=s.rindex('</body>')
tail=s[i:j]
# plugin: JANGAN membuka port MIDI lewat browser (port dipegang FL Studio). MIDI datang dari host lewat event 'midi'.
k0=tail.index("try { if (navigator.permissions && navigator.requestMIDIAccess)"); k1=tail.index("midiMark();",k0)
tail=tail[:k0]+tail[k1:]
tail='<button id="midiBtn" hidden><i class="md"></i></button>\n'+tail
s=s[:i]+'\n'+tail+s[j:]
s=s.replace('<button id="midiBtn"','<button id="midiBtn" hidden') if 'midiBtn' in s else s
open(out,'w',encoding='utf-8').write(s)
print('ok',len(s))
