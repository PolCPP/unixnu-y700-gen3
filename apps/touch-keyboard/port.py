#!/usr/bin/env python3
# port.py - makes app/Keyboard-*.swift from the OPPO Pad Mini project's keyboard: English texts, no Chinese input method, no files in /tmp.
import re, glob, os, sys
src = sys.argv[1]; out = sys.argv[2]
T = {
 '前往':'Go','搜索':'Search','发送':'Send','完成':'Done','换行':'Return',
 '复制':'Copy','粘贴':'Paste','剪切':'Cut','撤销':'Undo','全选':'Select all','保存':'Save','舒适':'Comfortable','Pro（含方向键）':'Pro (with arrow keys)',
 '新标签':'New tab','命令板':'Commands','终端切换':'Terminal','刷新':'Reload','返回':'Back','前进':'Forward','退出':'Quit','截屏':'Screenshot','强制退出':'Force quit',
 '清空':'Clear','粘贴并前往':'Paste and go','自动':'Automatic','浅色':'Light','深色':'Dark','停靠':'Docked','悬浮':'Floating','分裂':'Split',
 '窗口与多任务':'Windows','切应用':'Switch app','切同窗':'Next window','调度中心':'All windows','全屏':'Full screen','左桌面':'Space left','右桌面':'Space right','隐藏':'Hide',
 '最小化':'Minimise','关标签':'Close tab','退出应用':'Quit app','新建窗口':'New window','编辑与开发':'Editing','纯文本':'Plain paste','重做':'Redo','设置':'Settings',
 '系统与终端':'System and Terminal','聚焦搜索':'Spotlight','区域截屏':'Capture area','录屏工具':'Capture tool','程序坞':'Dock','立即锁屏':'Lock','终端中断':'Interrupt',
 'EOF 退出':'End of input','清屏':'Clear screen','切终端':'Terminal','前向删':'Delete ahead','退出/取消':'Cancel','macOS 桌面常用组合键':'Shortcuts',
 '停靠底部全宽':'Docked','悬浮迷你键盘':'Floating','分裂拇指键盘':'Split','收起键盘':'Hide keyboard',
 '选区模式 · 拖动选择文本':'Drag to select text','光标触控板 · 第二指轻点选字':'Drag to move, 2nd finger to select',
 'OPD 拼音':'Pinyin','简体拼音':'Pinyin','五笔':'Wubi','中文':'Chinese',
}
keep = set('地址 网址 邮箱 查找 回复'.split())
def once(s, a, b):
    if s.count(a) != 1: sys.exit(f'expected once: {a!r} ({s.count(a)})')
    return s.replace(a, b)
for path in sorted(glob.glob(os.path.join(src, '*.swift'))):
    n = os.path.basename(path); s = open(path).read()
    if n == 'OPDFocusMonitor.swift': continue   # own/FocusMonitor.swift takes its place
    s = re.sub(r'"((?:[^"\\\n]|\\.)*)"', lambda m: '"%s"' % T.get(m.group(1), m.group(1)) if not (n == 'OPDFocusMonitor.swift' and m.group(1) in ('搜索','发送') and 'desc.contains(' in s[max(0, m.start()-14):m.start()]) else m.group(0), s)
    if n == 'OPDKeyboardPanel.swift':
        i = s.index('/// Lightweight stdout telemetry logger'); j = s.index('// ----', i); s = s[:i] + s[j:]
        i = s.index('        case "ime:ping":'); j = s.index('        default:', i); s = s[:i] + '        case "dump": answerState()   // own/State.swift: no file in /tmp\n' + s[j:]
        i = s.index('        ipc.start()\n        imeIPC = ipc\n'); s = once(s, '        ipc.start()\n        imeIPC = ipc\n', '        _ = ipc // its input method is not part of this app\n')
    # Its tablet has a 3:2 screen, 672 x 1008 points, and many of its sizes are fixed for that. Here every size follows the screen:
    # keyboardScale (Scale.swift) is the screen's short side against theirs, set again whenever the screen changes.
    K = ' * keyboardScale'
    if n == 'OPDKeyboardPanel.swift':
        i = s.index('    private func computeTargetFrame() -> NSRect {'); j = s.index('    private func relayoutPanel(', i)
        f = s[i:j]
        f = once(f, '        if presentationMode == .floating {', '        updateKeyboardScale(for: sf.size)\n        let margin = keyboardMargin\n\n        if presentationMode == .floating {')
        f = once(f, 'min(352, vf.width - 16)', 'min(352 * keyboardScale, vf.width - 16)')
        f = once(f, 'let h: CGFloat = 258 //', 'let h: CGFloat = 258 * keyboardScale //')
        a = f.index('            // Split Thumb Keyboard'); f = f[:a] + '''            // Docked and split: the whole width of the screen
            let size = keyboardSize(for: sf.size)
            return NSRect(x: round(sf.midX - size.width * 0.5), y: round(sf.minY + keyboardBottomMargin), width: size.width, height: size.height)
        }
    }

'''
        f = once(f, '} else if presentationMode == .split {', '} else {')
        s = s[:i] + f + s[j:]
        s = once(s, 'min(352, vf.width - 16), height: 258)', 'min(352 * keyboardScale, vf.width - 16), height: 258 * keyboardScale)')
        s = once(s, 'let innerW = max(20, size.width - inset * 2)', 'let side: CGFloat = floating ? inset : 1\n        let innerW = max(20, size.width - side * 2)').replace('let floating = (presentationMode == .floating)\n        let tbH', 'let tbH')
        s = once(s, 'let inset: CGFloat = 4.0\n        let side', 'let inset: CGFloat = 4.0\n        let floating = (presentationMode == .floating)\n        let side')
        s = once(s, 'let content = bounds.insetBy(dx: inset, dy: inset)', 'let content = bounds.insetBy(dx: bounds.width > 500 * keyboardScale ? 0 : inset, dy: bounds.width > 500 * keyboardScale ? 0 : inset)   // docked: to the edges of the screen')
        s = once(s, 'let innerH = max(40, size.height - inset * 2)', 'let low: CGFloat = floating ? inset : 1\n        let innerH = max(40, size.height - inset - low)')
        s = once(s, 'y: inset + kvH, width: innerW', 'y: low + kvH, width: innerW').replace('y: inset, width: innerW', 'y: low, width: innerW')
        for v in ('topBarView.frame = NSRect(x: ', 'keyView.frame = NSRect(x: ', 'candidateGridView.frame = NSRect(x: '): s = once(s, v + 'inset', v + 'side')
        if s.count('* 0.405') != 2: sys.exit('split panels')
        s = s.replace('* 0.405', '* keyboardHalf')   # the two halves' panels go as far as their keys
        # Split: the bar knows of it, and touches between the halves are to go to what is behind: a window whose ignoresMouseEvents was set, even to false,
        # takes everything inside its frame; left alone, only what is over something drawn.
        for v in ('            ', '        '): s = once(s, f'\n{v}topBarView.isFloating = floating\n', f'\n{v}topBarView.isFloating = floating\n{v}topBarView.isSplit = (presentationMode == .split)\n')
        for v in ('        panel.ignoresMouseEvents = true\n', '            self.panel.ignoresMouseEvents = false\n', '        panel.ignoresMouseEvents = false\n'): s = once(s, '\n' + v, '\n')
        s = once(s, 'if isVisible && panel.frame.contains(pt) { return true }', 'if isVisible && panel.frame.contains(pt) && (presentationMode != .split || min(pt.x - panel.frame.minX, panel.frame.maxX - pt.x) <= panel.frame.width * keyboardHalf) { return true }')
        # Once, right after login, the keyboard stayed 16 points too low, at a place that only the slide-in passes. So the slide does not end by itself:
        # it stays at its last picture until settle() takes it away, which draws the keyboard again at its place whatever happened meanwhile.
        s = once(s, '                containerView.layer?.add(slide, forKey: "opdShowSlide")\n', '''                slide.isRemovedOnCompletion = false
                slide.fillMode = .both
                containerView.layer?.add(slide, forKey: "opdShowSlide")
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.45) { [weak self] in self?.settle() }
''')
        s = once(s, '            let slide = CABasicAnimation(keyPath: "transform")\n', '            containerView.layer?.removeAnimation(forKey: "opdShowSlide")\n            let slide = CABasicAnimation(keyPath: "transform")\n')
        s = once(s, '    private func relayoutPanel(animated: Bool) {\n', '''    private func settle() {
        guard isVisible else { return }
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        containerView.layer?.removeAnimation(forKey: "opdShowSlide")
        containerView.layer?.transform = CATransform3DIdentity
        CATransaction.commit()
        let target = computeTargetFrame()
        if presentationMode != .floating && panel.frame != target {
            panel.setFrame(target, display: true)
            layoutContainerSubviews(in: target.size)
            syncCalloutPanelFrame(for: target)
        }
    }

    private func relayoutPanel(animated: Bool) {
        defer { settle() }
''')
        # Hidden twice: the second time took the first one's right to take the window away when it has faded. It stayed, unseen, its keys 22 points too low.
        s = once(s, '    func hide(animated: Bool = true, manual: Bool = false) {\n        visibilityGeneration &+= 1\n', '    func hide(animated: Bool = true, manual: Bool = false) {\n        if isVisible { visibilityGeneration &+= 1 }\n')
        # A hidden keyboard holds nothing: what its fingers hold down is let go, and a finger that stays on the glass while it fades starts nothing new.
        s = once(s, '        keyView.resetAllInputState(sendClear: true)\n', '        topBarView.handlePointerUp(at: .zero, cancelled: true)\n        keyView.resetAllInputState(sendClear: true)\n        keyView.isOff = true\n')
        s = once(s, '            isVisible = true\n', '            letGo()\n            keyView.isOff = false\n            isVisible = true\n')
        s = once(s, '    func toggle() {\n', '''    func letGo() {
        keyView.letGo()
        topBarView.handlePointerUp(at: .zero, cancelled: true)
    }
    /// No finger is on the glass any more, as the screen itself says: a key still held by one was lifted without a word.
    func noFingers() { if isVisible && keyView.holdsLifted { letGo() } }

    func toggle() {
''')
        s = once(s, 'floating ? 38.0 : 44.0', '(floating ? 38.0 : 44.0) * keyboardScale')
    if n in ('OPDMultiTouchKeyView.swift', 'OPDTopBarView.swift'):
        s = re.sub(r'(systemFont\(ofSize: |SymbolConfiguration\(pointSize: )((?:\w+ \? )?[\w.]+(?: : [\w.]+)?)(, weight)', lambda m: f'{m[1]}({m[2]}){K}{m[3]}', s)
        s = re.sub(r'(let (?:padX|padTop|grabberH|padBottom|rowGap|keyGap|gap|pad|rowH|expW|minChipW|corner|pillW|pillH|mainOffsetY): CGFloat = )([^\n/{]+?)( *//[^\n]*)?\n', lambda m: f'{m[1]}({m[2]}){K}{m[3] or ""}\n', s)
        s = s.replace('Int((pointSize * 10).rounded())', 'Int((pointSize * keyboardScale * 10).rounded())').replace('Int((size * 10).rounded())', 'Int((size * keyboardScale * 10).rounded())')   # pictures kept by size
        s = s.replace('(isCompactFloating ? 3 : 12) * keyboardScale', 'isCompactFloating ? 3 * keyboardScale : keyboardBottomPadding').replace('(isCompactFloating ? 5 : 7) * keyboardScale', '(isCompactFloating ? 5 : 7) * keyboardScale * keyboardGaps').replace('(isCompactFloating ? 4 : 6) * keyboardScale', '(isCompactFloating ? 4 * min(keyboardGaps, 1.1) : 6 * keyboardGaps) * keyboardScale').replace('* keyboardScale, weight', '* keyboardScale * ' + ('keyboardBarLetters' if n == 'OPDTopBarView.swift' else 'keyboardLetters') + ', weight')
        s = s.replace('(isCompactFloating ? 7 : 8) * keyboardScale', 'isCompactFloating ? 7 * keyboardScale : keyboardSidePadding').replace('(isFloating ? 7 : 10) * keyboardScale', 'isFloating ? 7 * keyboardScale : keyboardSidePadding + 2')
    if n == 'OPDTopBarView.swift':
        s = re.sub(r'private static let (font\w+)( *)= (NSFont[^\n]*)', r'private static var \1\2: NSFont { \3 }', s)   # not kept from the first screen
        i = s.index('        let availW = max(0, bounds.width - padX * 2'); j = s.index('        needsDisplay = true\n', i)   # Scale.swift places them
        s = s[:i] + '''        laidOutItems = topBarPlaces(specs, width: bounds.width, split: isSplit, pad: padX, gap: isFloating ? gap : min(gap, 6 * keyboardScale)).filter { $0.item.action != .spacer }
            .map { LaidOutItem(item: $0.item, frame: NSRect(x: round($0.x), y: round(y), width: round($0.width), height: round(h))) }
''' + s[j:]
        s = once(s, '    var isChineseActive: Bool = false {', '    var isSplit: Bool = false { didSet { if oldValue != isSplit { rebuildItems() } } }\n    var isChineseActive: Bool = false {')
        s = once(s, 'lo.frame.width >= 56 {', 'lo.frame.width >= lo.item.minWidth * 0.98 * keyboardScale * max(1, keyboardBarLetters) {')   # else the picture alone
        # The line under the bar: split, one in each half
        s = once(s, '    private let preeditLayer: CALayer = {', '    private let dividerRight = CALayer()\n    private let preeditLayer: CALayer = {')
        s = once(s, '            root.addSublayer(dividerLayer)\n', '            root.addSublayer(dividerLayer)\n            dividerRight.actions = Self.noImplicitActions\n            root.addSublayer(dividerRight)\n')
        s = once(s, 'dividerLayer.frame = CGRect(x: 10, y: bounds.height - 1.0, width: max(0, bounds.width - 20), height: 0.75)', '''let half = isSplit ? round(bounds.width * keyboardHalf) : bounds.width
        dividerLayer.frame = CGRect(x: 10, y: bounds.height - 1.0, width: max(0, half - 20), height: 0.75)
        dividerRight.frame = dividerLayer.frame.offsetBy(dx: bounds.width - half, dy: 0)
        dividerRight.isHidden = !isSplit''')
        s = once(s, 'dividerLayer.backgroundColor = isDark', 'defer { dividerRight.backgroundColor = dividerLayer.backgroundColor }\n        dividerLayer.backgroundColor = isDark')
        s = once(s, '    private func handlePointerUp(', '    func handlePointerUp(')
    if n == 'OPDMultiTouchKeyView.swift':
        # Fingers whose end never comes: a window that is hidden under them is told nothing more, and the keyboard would hold their keys for ever.
        s = once(s, '    private(set) var cursorTrackpadActive: Bool = false\n', '''    private(set) var cursorTrackpadActive: Bool = false
    var isOff = false                                   // hidden: nothing starts
    private var dropped: Set<TouchContactID> = []       // let go while still on the glass: they do nothing more until they are lifted
''')
        s = once(s, '    func resetAllInputState(sendClear: Bool) {\n', '''    /// Ends everything that a finger or the pointer holds: keys, modifiers, repeats, the cursor mode. Nothing held: nothing to do.
    func letGo() { if !contacts.isEmpty || cursorTrackpadActive || isDraggingGrabber { resetAllInputState(sendClear: true) } }
    /// Is something held by a finger, or by a mouse button that is not down?
    var holdsLifted: Bool { hasActiveDirectContacts || !contacts.isEmpty && NSEvent.pressedMouseButtons & 1 == 0 }

    func resetAllInputState(sendClear: Bool) {
        dropped.formUnion(contacts.keys)
        if let id = cursorSelectFingerID { dropped.insert(id) }
''')
        s = once(s, '        if sendClear {\n            bridge?.clearAllKeys()\n        }\n', '        bridge?.clearAllKeys()   // always: what was down is forgotten here\n')
        s = once(s, '        lastDirectGRTime = now\n', '''        lastDirectGRTime = now
        let down = isOff || !dropped.isEmpty ? Set(event.touches(matching: .touching, in: self).map { TouchContactID(touch: $0) }) : []
        if isOff { dropped = down; return }
        defer { dropped.formIntersection(down) }
''')
        s = once(s, 'if contacts[ltid] == nil && cursor', 'if contacts[ltid] == nil && !dropped.contains(ltid) && cursor')
        s = once(s, '            let tid = TouchContactID(touch: t)\n', '''            let tid = TouchContactID(touch: t)
            if phase == .began { dropped.remove(tid) } else if dropped.contains(tid) { continue }
''')
        s = once(s, '        if !contacts.isEmpty && contacts[mouseID] == nil { return }\n', '        if contacts[mouseID] != nil { letGo() }      // its button came up unseen\n        if !contacts.isEmpty { return }\n')
        s = once(s, '        if cursorTrackpadActive {\n            cursorSelectingText = true\n', '        if isOff { return }\n        if cursorTrackpadActive {\n            cursorSelectingText = true\n')
        # Split: each half's keys are laid out inside their half, whatever the gaps are
        s = once(s, 'gap: CGFloat, width: CGFloat) {\n        guard !specs.isEmpty else { return }\n', '''gap: CGFloat, width: CGFloat, from: CGFloat = 0) {
        guard !specs.isEmpty else { return }
        if let g = specs.firstIndex(where: { $0.id.hasPrefix("split_gap") }) {
            let half = round(width * keyboardHalf)
            layoutRow(Array(specs[..<g]), y: y, height: height, padX: padX, gap: gap, width: half)
            layoutRow(Array(specs[(g + 1)...]), y: y, height: height, padX: padX, gap: gap, width: half, from: width - half)
            return
        }
''')
        s = once(s, 'var x = padX\n        for (idx, sp)', 'var x = from + padX\n        for (idx, sp)'); s = once(s, 'max(width - padX - x, 14)', 'max(from + width - padX - x, 14)')
        # and the picture of the keys is two layers, for macOS gives a layer with a picture all touches inside its frame
        s = once(s, '    private let highlightLayers: [CALayer]', '    private let keyplaneRight = CALayer()\n    private let highlightLayers: [CALayer]')
        s = once(s, '            root.addSublayer(keyplaneLayer)\n', '            root.addSublayer(keyplaneLayer)\n            keyplaneRight.actions = Self.noImplicitActions\n            root.addSublayer(keyplaneRight)\n')
        s = once(s, '        "path": NSNull(),\n', '        "path": NSNull(),\n        "contentsRect": NSNull(),\n')
        s = once(s, '        keyplaneLayer.frame = bounds\n', '''        let half = isSplitLayout ? round(bounds.width * keyboardHalf) : bounds.width, part = half / bounds.width
        keyplaneLayer.frame = CGRect(x: 0, y: 0, width: half, height: bounds.height)
        keyplaneLayer.contentsRect = CGRect(x: 0, y: 0, width: part, height: 1)
        keyplaneRight.frame = CGRect(x: bounds.width - half, y: 0, width: half, height: bounds.height)
        keyplaneRight.contentsRect = CGRect(x: 1 - part, y: 0, width: part, height: 1)
        keyplaneRight.contentsScale = scale
        keyplaneRight.contents = isSplitLayout ? baseImg : nil
        keyplaneRight.isHidden = !isSplitLayout
''')
        # The sign for moving the cursor stands in the finger's half
        s = once(s, 'let pr = NSRect(x: round((bounds.width - pillW) * 0.5), y: round((bounds.height - pillH) * 0.48), width: pillW, height: pillH)', '''let half = isSplitLayout ? round(bounds.width * keyboardHalf) : bounds.width, w = min(pillW, half - 8)
            let from = contacts.values.contains { $0.isCursorDrag && $0.startPoint.x > bounds.midX } ? bounds.width - half : 0
            let pr = NSRect(x: round(from + (half - w) * 0.5), y: round((bounds.height - pillH) * 0.48), width: w, height: pillH)''')
        s = once(s, '        let isz = img.size\n', '        let fit = min(1, rect.width / img.size.width, rect.height * 0.8 / img.size.height), isz = NSSize(width: img.size.width * fit, height: img.size.height * fit)\n')
        # Letters never larger than their key; a long name on the space bar gets smaller, then shorter
        s = once(s, 'ofSize: (mainSize) * keyboardScale * keyboardLetters,', 'ofSize: min((mainSize) * keyboardScale * keyboardLetters, gr.height * 0.55, gr.width * 0.66),')
        s = once(s, 'ofSize: (isCompactFloating ? 9.5 : 10.5) * keyboardScale * keyboardLetters,', 'ofSize: min((isCompactFloating ? 9.5 : 10.5) * keyboardScale * keyboardLetters, gr.height * 0.3, gr.width * 0.38),')
        i = s.index('    private func drawCenteredText('); j = s.index('    private func drawSFSymbol(', i)
        s = s[:i] + '''    private func drawCenteredText(_ whole: String, in rect: NSRect, font: NSFont, color: NSColor) {
        var text = whole, attr: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: color]
        var sz = (text as NSString).size(withAttributes: attr)
        let room = rect.width - 4 * keyboardScale, smaller = min(1, room / max(1, sz.width), rect.height * 0.55 / font.pointSize)
        if smaller < 1 {
            attr[.font] = font.withSize(max(font.pointSize * smaller, min(font.pointSize, 9)))
            sz = (text as NSString).size(withAttributes: attr)
        }
        while sz.width > room && text.count > 3 {
            text = String(text.dropLast(text.hasSuffix("…") ? 2 : 1)) + "…"
            sz = (text as NSString).size(withAttributes: attr)
        }
        (text as NSString).draw(at: NSPoint(x: round(rect.midX - sz.width * 0.5), y: round(rect.midY - sz.height * 0.5)), withAttributes: attr)
    }

''' + s[j:]
    if n == 'OPDKeyboardLayout.swift': s = once(s, 'compact ? 58 : 96)', 'compact ? 58 : 106)')   # "Paste and go" is longer than the original's
    if n == 'OPDInputSourceManager.swift':
        s = once(s, '        isChineseActive\n            && !currentSourceID', '        false && isChineseActive\n            && !currentSourceID')
    s = s.replace('/tmp/opd-touch-ui.log', 'the standard output')
    left = [m for m in re.findall(r'"((?:[^"\\\n]|\\.)*)"', '\n'.join(l for l in s.split('\n') if not l.strip().startswith('//'))) if re.search('[\u4e00-\u9fff]', m) and m not in keep and m not in ('搜索','发送') and 'foreign CJK' not in m]
    if left: sys.exit(f'{n}: not translated: {left}')
    open(os.path.join(out, n), 'w').write(s)
