(async()=>{const v=document.querySelector("video"),w=ms=>new Promise(r=>setTimeout(r,ms));v.muted=true;v.loop=true;await v.play();await w(1000);
const q=()=>v.getVideoPlaybackQuality();let a=q(),t=performance.now();await w(3000);let b=q(),s=(performance.now()-t)/1000;
let out=((b.totalVideoFrames-a.totalVideoFrames-(b.droppedVideoFrames-a.droppedVideoFrames))/s).toFixed(1)+" shown/s, dropped "+(b.droppedVideoFrames-a.droppedVideoFrames);
const seek=[];for(const p of [10,2,7.3,13,0.5,9.1]){t=performance.now();v.currentTime=p;await Promise.race([new Promise(r=>v.addEventListener("seeked",r,{once:true})),w(4000)]);seek.push(Math.round(performance.now()-t))}
await w(500);a=q();t=performance.now();await w(1500);b=q();
return out+", jumps "+seek.join("/")+" ms, after "+((b.totalVideoFrames-a.totalVideoFrames)/((performance.now()-t)/1000)).toFixed(1)+"/s, "+v.videoWidth+"x"+v.videoHeight+", "+(v.error?v.error.message:"no error")})()
