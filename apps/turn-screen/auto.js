// Turns the picture when the tablet is held another way for a moment. It acts only on a change, so the Turn Screen button still wins until then.
ObjC.import('Foundation');
ObjC.bindFunction('sysctlbyname', ['int', ['char *', 'void *', 'void *', 'void *', 'unsigned long']]);
const ways = {'AAAAAA==': 0, 'WgAAAA==': 90, 'tAAAAA==': 180, 'DgEAAA==': 270};  // the four-byte number as base64
function run(a) {
  const v = $.NSMutableData.dataWithLength(4), n = $.NSMutableData.alloc.initWithBase64EncodedStringOptions($('BAAAAAAAAAA='), 0);
  const read = () => $.sysctlbyname(a[0] || 'kern.tb321fu_motion', v.mutableBytes, n.mutableBytes, $(), 0) === 0 ? v.base64EncodedStringWithOptions(0).js : 'none';
  if (a[0]) return read() + ' ' + read();
  $.NSBundle.bundleWithPath('/System/Library/PrivateFrameworks/MonitorPanel.framework').load;
  for (let last = -1;; delay(0.4)) {
    const way = ways[read()];
    if (way === undefined || way === last) continue;
    last = way;
    const d = $.NSClassFromString('MPDisplayMgr').alloc.init.displays.objectAtIndex(0);
    if (d.orientation !== way) d.setOrientation(way);
  }
}
