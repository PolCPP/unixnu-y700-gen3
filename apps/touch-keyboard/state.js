// Asks the running keyboard for its state ("dump") and prints the answer; changes nothing:  osascript -l JavaScript state.js
// "trusted": may it type. In the session of the person who is logged in; from elsewhere there may be no answer.
ObjC.import('Foundation')
function run() {
  let answer
  ObjC.registerSubclass({ name: 'KeyboardAnswer', methods: { 'got:': { types: ['void', ['id']], implementation: n => { answer = ObjC.unwrap(n.object) } } } })
  const center = $.NSDistributedNotificationCenter.defaultCenter, me = $.KeyboardAnswer.alloc.init
  center.addObserverSelectorNameObjectSuspensionBehavior(me, 'got:', 'org.unixnu.opdkbd.State', $(), 4)
  center.postNotificationNameObjectUserInfoDeliverImmediately('org.unixnu.opdkbd.Command', 'dump', $(), true)
  for (let n = 0; n < 30 && !answer; n++) $.NSRunLoop.currentRunLoop.runUntilDate($.NSDate.dateWithTimeIntervalSinceNow(0.1))
  return answer || 'no answer: it does not run, or it is the older one'
}
