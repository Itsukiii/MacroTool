const fs=require('fs');
function stats(a) {
 a.sort((x,y)=>x-y);
 let n=a.length;
 return [ (a[(n-1)>>1]+a[n>>1])/2, a[Math.ceil(n*.95)-1], a[n-1]].map(x=>+x.toFixed(4)).join('/');
}
for(const v of ['before','after']){
 const read=i=>fs.readFileSync('build/'+v+'5/'+i+'.txt','utf8').trim().split(/\r?\n/).map(s=>s.split(' '));
 const r=read(5),f=t=>r.filter(x=>x[0]===t), cold=[1,2,3,4,5].map(i=>read(i)[0]),warm=f("open").slice(1),moves=f("move");
 console.log(v);
 for(let a of [cold,warm])console.log('open n',a.length,'layers',stats(a.map(x=>Math.max(+x[2],+x[3],+x[4]))),'queue drained',stats(a.map(x=>+x[5])),'layer gap',stats(a.map(x=>Math.abs(x[3]-x[4]))));
 console.log('move n',moves.length,'queue/regions/dispatch/draw/end',...[1,2,3,4,5].map(i=>stats(moves.map(x=>+x[i]))),'interval',stats(moves.slice(1).map((x,i)=>x[6]-moves[i][6])),'burst',stats(f('burst').map(x=>+x[1])), 'ok',f('burst').filter(x=>+x[2]).length);
 for(let m=0;m<4;m++){
 let intervals=[],first=[],frames=[],prep=[],ok=0;
 for(const x of f('tab').filter(x=>x[1]==m)){
   let prev,n=0;
   prep.push(+x[3]);
   for(let p of x.slice(4)){
     let [t,pos]=p.split(':').map(Number);
     if(!prev)first.push(t);else intervals.push(t-prev);
     prev=t;n++;
     if(pos===1-x[2]%2){ok++;break}
   }
   frames.push(n);
 }
 console.log('mode',m,'prep',stats(prep),'frames',frames.reduce((a,b)=>a+b,0),'first',stats(first),'interval',stats(intervals),'over33',intervals.filter(x=>x>33).length,'landed',ok)
 }
 console.log(f("resources").map(x=>x.join(" ")).join("\n"));
}
