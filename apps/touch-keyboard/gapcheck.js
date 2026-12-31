// osascript -l JavaScript gapcheck.js  - reads only, clicks nothing: asks macOS which program's window a click would reach, from left to right through the keyboard
ObjC.import('AppKit'); ObjC.import('CoreGraphics'); $.NSApplication.sharedApplication
var l = ObjC.deepUnwrap(ObjC.castRefToObject($.CGWindowListCopyWindowInfo($.kCGWindowListOptionOnScreenOnly, 0))), own = {}, h = $.NSScreen.screens.js[0].frame.size.height
l.forEach(function (w) { own[w.kCGWindowNumber] = w.kCGWindowOwnerName })
// the keyboard's own panel: the widest of its windows that starts at the left edge or, floating, the one with the lowest layer
var k = l.filter(function (w) { return /touch.?keyboard/i.test(w.kCGWindowOwnerName) && w.kCGWindowBounds.Height > 100 }).sort(function (a, b) { return a.kCGWindowLayer - b.kCGWindowLayer })[0]
var out = []
if (!k) out.push('the keyboard is not shown')
else {
  var b = k.kCGWindowBounds; out.push('keyboard ' + JSON.stringify(b))
  ;[0.17, 0.5, 0.83].forEach(function (v) {
    var row = []
    for (var i = 1; i < 20; i++) {
      var n = $.NSWindow.windowNumberAtPointBelowWindowWithWindowNumber($.NSMakePoint(b.X + b.Width * i / 20, h - (b.Y + b.Height * v)), 0)
      row.push(n == k.kCGWindowNumber ? 'KEYS' : '(' + (own[n] || n) + ')')
    }
    out.push('height ' + v + ': ' + row.join(' '))
  })
}
out.join('\n')
