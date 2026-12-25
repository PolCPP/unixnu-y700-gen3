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
 '选区模式 · 拖动选择文本':'Drag to select text','光标触控板 · 第二指轻点选字':'Drag to move the cursor, tap a second finger to select',
 'OPD 拼音':'Pinyin','简体拼音':'Pinyin','五笔':'Wubi','中文':'Chinese',
}
keep = set('地址 网址 邮箱 查找 回复'.split())
def once(s, a, b):
    if s.count(a) != 1: sys.exit(f'expected once: {a!r} ({s.count(a)})')
    return s.replace(a, b)
for path in sorted(glob.glob(os.path.join(src, '*.swift'))):
    n = os.path.basename(path); s = open(path).read()
    s = re.sub(r'"((?:[^"\\\n]|\\.)*)"', lambda m: '"%s"' % T.get(m.group(1), m.group(1)) if not (n == 'OPDFocusMonitor.swift' and m.group(1) in ('搜索','发送') and 'desc.contains(' in s[max(0, m.start()-14):m.start()]) else m.group(0), s)
    if n == 'OPDKeyboardPanel.swift':
        i = s.index('/// Lightweight stdout telemetry logger'); j = s.index('// ----', i); s = s[:i] + s[j:]
        i = s.index('        case "ime:ping":'); j = s.index('        default:', i); s = s[:i] + s[j:]        # no state file in /tmp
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
        s = s.replace('* 0.405', '* 0.428')   # the two halves' panels go as far as their keys
        s = once(s, 'floating ? 38.0 : 44.0', '(floating ? 38.0 : 44.0) * keyboardScale')
    if n in ('OPDMultiTouchKeyView.swift', 'OPDTopBarView.swift'):
        s = re.sub(r'(systemFont\(ofSize: |SymbolConfiguration\(pointSize: )((?:\w+ \? )?[\w.]+(?: : [\w.]+)?)(, weight)', lambda m: f'{m[1]}({m[2]}){K}{m[3]}', s)
        s = re.sub(r'(let (?:padX|padTop|grabberH|padBottom|rowGap|keyGap|gap|pad|rowH|expW|minChipW|corner|pillW|pillH|mainOffsetY): CGFloat = )([^\n/{]+?)( *//[^\n]*)?\n', lambda m: f'{m[1]}({m[2]}){K}{m[3] or ""}\n', s)
        s = s.replace('Int((pointSize * 10).rounded())', 'Int((pointSize * keyboardScale * 10).rounded())').replace('Int((size * 10).rounded())', 'Int((size * keyboardScale * 10).rounded())')   # pictures kept by size
        s = s.replace('(isCompactFloating ? 3 : 12) * keyboardScale', 'isCompactFloating ? 3 * keyboardScale : keyboardBottomPadding').replace('(isCompactFloating ? 5 : 7) * keyboardScale', '(isCompactFloating ? 5 : 7) * keyboardScale * keyboardGaps').replace('(isCompactFloating ? 4 : 6) * keyboardScale', '(isCompactFloating ? 4 : 6) * keyboardScale * keyboardGaps').replace('* keyboardScale, weight', '* keyboardScale * keyboardLetters, weight')
        s = s.replace('(isCompactFloating ? 7 : 8) * keyboardScale', 'isCompactFloating ? 7 * keyboardScale : keyboardSidePadding').replace('(isFloating ? 7 : 10) * keyboardScale', 'isFloating ? 7 * keyboardScale : keyboardSidePadding + 2')
    if n == 'OPDTopBarView.swift':
        s = re.sub(r'private static let (font\w+)( *)= (NSFont[^\n]*)', r'private static var \1\2: NSFont { \3 }', s)   # not kept from the first screen
        s = s.replace('$1.minWidth', '$1.minWidth * keyboardScale').replace('max(sp.minWidth, flexW) : (sp.minWidth * scale)', 'max(sp.minWidth * keyboardScale, flexW) : (sp.minWidth * keyboardScale * scale)')
    if n == 'OPDInputSourceManager.swift':
        s = once(s, '        isChineseActive\n            && !currentSourceID', '        false && isChineseActive\n            && !currentSourceID')
    if n == 'OPDFocusMonitor.swift':
        i = s.index('            _ = OPDUnlockDaemonClient.reconcileNativeLockCycle('); j = s.index('            )\n', i) + len('            )\n'); s = s[:i] + s[j:]
    s = s.replace('/tmp/opd-touch-ui.log', 'the standard output')
    left = [m for m in re.findall(r'"((?:[^"\\\n]|\\.)*)"', '\n'.join(l for l in s.split('\n') if not l.strip().startswith('//'))) if re.search('[\u4e00-\u9fff]', m) and m not in keep and m not in ('搜索','发送') and 'foreign CJK' not in m]
    if left: sys.exit(f'{n}: not translated: {left}')
    open(os.path.join(out, n), 'w').write(s)
