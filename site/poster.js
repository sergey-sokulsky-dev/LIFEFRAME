// Рисует экран 480x800 по тем же координатам, что app_display.cpp:
// сверху прожитое (клетка это неделя), снизу эта неделя (квадрат это день).
function drawPoster(cv,c,now){
  const ctx=cv.getContext('2d');
  const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
  const civil=(y,m,d)=>Date.UTC(y,m-1,d)/864e5;
  const td=civil(now.y,now.m,now.d);
  let age=now.y-c.by;
  if(now.m<c.bm||(now.m===c.bm&&now.d<c.bd))age--;
  age=Math.max(0,age);
  const since=Math.max(0,td-civil(c.by+age,c.bm,c.bd));
  const curCol=clamp(Math.floor(since/7),0,51);
  const lived=td<civil(c.by,c.bm,c.bd)?0:age*52+curCol;

  const bg=c.dark?'#0e0e0d':'#efeee8',fg=c.dark?'#efeee8':'#0e0e0d',acc='#e0261c';
  const rect=(x,y,w,h,col)=>{ctx.fillStyle=col;ctx.fillRect(x,y,w,h)};
  rect(0,0,480,800,bg);

  const week=c.pwr!==2,top=20,bottom=week?682:772;
  const count=Math.min(lived,18000)+1;
  let pitch=32,gap,cols,rows;
  for(;;pitch--){
    gap=Math.max(2,Math.floor((pitch*28+50)/100));
    cols=Math.floor(448/pitch);rows=Math.ceil(count/cols);
    if(pitch<=4||rows*pitch-gap<=bottom-top)break;
  }
  const n=pitch-gap,gx=Math.floor((480-(cols*pitch-gap))/2),gy=top+Math.floor((bottom-top-(rows*pitch-gap))/2);
  const at=i=>[gx+(i%cols)*pitch,gy+Math.floor(i/cols)*pitch];
  for(let i=0;i<count-1;i++)rect(...at(i),n,n,fg);
  const [x,y]=at(count-1);
  if(n>=11)rect(x,y,n,n,acc);
  else{const mx=x+Math.floor(n/2),my=y+Math.floor(n/2);rect(mx-7,my-7,15,15,bg);rect(mx-6,my-6,13,13,acc);}

  if(week){
    const today=(td+3)%7; // 0 = понедельник
    for(let i=0;i<7;i++){
      const x=33+i*60;
      if(i<today)rect(x,716,53,53,fg);
      else if(i===today)rect(x,716,53,53,acc);
      else{rect(x,716,53,53,fg);rect(x+3,719,47,47,bg);}
    }
  }
  return {age,livedWks:lived};
}
