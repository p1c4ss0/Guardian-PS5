// Exercise the embedded TV script without a console, browser or network.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const page = fs.readFileSync(__dirname+'/playtime.html','utf8');
const events = {}, nodes = {}, pending = [], timers = new Map();
const listen = (name,fn) => events[name]=fn;
let serial=0;
const document = {
  addEventListener:listen, hidden:false,
  getElementById(id) {
    return nodes[id] ||= {style:{},getElementsByTagName:()=>Array(3).fill({textContent:'00'}),
      hasAttribute(key){return key in this}, removeAttribute(key){delete this[key]}};
  }
};
vm.runInNewContext(page.split('<script>')[1].split('</script>')[0], {
  document,window:{addEventListener:listen},
  setTimeout(fn){timers.set(++serial,fn);return serial},
  clearTimeout(id){timers.delete(id)},
  fetch(url){
    assert.equal(url,'/playtime/VIEW_TOKEN');
    return new Promise(resolve=>pending.push(resolve));
  }
});
function tick(){
  assert.equal(timers.size,1);
  const [id,fn]=timers.entries().next().value;
  timers.delete(id);fn();
}
async function respond(ok,name='River'){
  pending.shift()({ok,status:ok?200:400,json:async()=>({name,used:6317000,counted:6317000,limit:105})});
  await new Promise(resolve=>setImmediate(resolve));
}
(async()=>{
  await respond(true);
  assert.equal(nodes.label.textContent,'Daily time is up');
  tick();await respond(false);
  assert(nodes.card.hidden);
  tick();await respond(true);assert(!nodes.card.hidden);
  tick();tick();tick(); // A timed out read comes back after retry starts.
  await respond(true,'Stale');assert(nodes.card.hidden);
  await respond(true);assert.equal(nodes.name.textContent,'River');
  document.hidden=true;events.visibilitychange();
  assert(nodes.card.hidden && !timers.size);
  document.hidden=false;events.visibilitychange();await respond(true);
  assert(!nodes.card.hidden);
  events.pagehide();assert(nodes.card.hidden);
  events.pageshow();await respond(true);assert(!nodes.card.hidden);
  for(let n=0;n<4;n++){tick();await respond(false)}
  assert(nodes.card.hidden && !timers.size && !nodes.name.textContent);
  assert.match(nodes.message.textContent,/view 400/);
  console.log('TV refresh recovery, stale response, visibility and bounded retry passed');
})();
