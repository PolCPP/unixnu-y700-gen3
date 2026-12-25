# cvtest.py [NAME...] - OpenCV's OpenCL kernels against the same functions on the processor. One line each: how many values differ, by how much.
import sys, time, numpy as np, cv2
cv2.ocl.setUseOpenCL(True); assert cv2.ocl.useOpenCL(); print(cv2.__version__, cv2.ocl.Device_getDefault().name())
r = np.random.default_rng(5); H, W = 960, 1280
def scene(k):
    r = np.random.default_rng(9); im = np.full((H, W), 110, np.uint8)
    for i in range(900):
        x, y, a, b, v = r.integers(0, W), r.integers(0, H), r.integers(6, 70), r.integers(6, 70), int(r.integers(0, 256))
        if i % 3: cv2.rectangle(im, (int(x), int(y)), (int(x + a), int(y + b)), v, -1)
        else: cv2.ellipse(im, (int(x), int(y)), (int(a), int(b)), float(r.integers(0, 180)), 0, 360, v, -1)
    im = cv2.GaussianBlur(im, (0, 0), 0.8)
    if k: im = cv2.warpAffine(im, cv2.getRotationMatrix2D((W / 2, H / 2), 12, 0.9), (W, H), borderValue=110)
    n = np.random.default_rng(20 + k).normal(0, 2, im.shape); return np.clip(im + n, 0, 255).astype(np.uint8)
cv2.ocl.setUseOpenCL(False); A, B2 = scene(0), scene(1); cv2.ocl.setUseOpenCL(True)
C = cv2.merge([A, B2, 255 - A]); C4 = cv2.merge([A, B2, 255 - A, B2 // 2]); F = A.astype(np.float32) / 255; F3 = C.astype(np.float32) / 255; S = (A.astype(np.int16) - 128) * 100; I = S.astype(np.int32) * 77
M = cv2.getRotationMatrix2D((W / 2, H / 2), 20, 1.1); P = np.array([[1, .1, 5], [.05, 1.1, -9], [1e-4, 5e-5, 1]]); mx, my = np.meshgrid(np.arange(W, dtype=np.float32), np.arange(H, dtype=np.float32)); mx, my = mx + 5 * np.sin(my / 30), my + 5 * np.cos(mx / 30)
T = []
def t(name, f, *a): T.append((name, f, a))
for n, x in (('u8', A), ('u8x3', C), ('u8x4', C4), ('f32', F), ('f32x3', F3), ('s16', S)):
    t(f'blur gauss 5 {n}', lambda a: cv2.GaussianBlur(a, (5, 5), 0), x); t(f'blur gauss 7 s2 {n}', lambda a: cv2.GaussianBlur(a, (7, 7), 2, sigmaY=2, borderType=cv2.BORDER_REFLECT_101), x)
    t(f'blur gauss 21 {n}', lambda a: cv2.GaussianBlur(a, (21, 21), 4), x); t(f'box 5 {n}', lambda a: cv2.blur(a, (5, 5)), x); t(f'filter2D {n}', lambda a: cv2.filter2D(a, -1, np.array([[1, 2, 0], [0, -3, 1], [1, 0, .5]], np.float32)), x)
    for k, v in (('nearest', 0), ('linear', 1), ('cubic', 2), ('area', 3)):
        t(f'resize {k} down {n}', lambda a, v=v: cv2.resize(a, (533, 400), interpolation=v), x); t(f'resize {k} up {n}', lambda a, v=v: cv2.resize(a, (1700, 1300), interpolation=v), x)
        if v < 3: t(f'affine {k} {n}', lambda a, v=v: cv2.warpAffine(a, M, (W, H), flags=v), x); t(f'perspective {k} {n}', lambda a, v=v: cv2.warpPerspective(a, P, (W, H), flags=v), x)
    t(f'remap {n}', lambda a: cv2.remap(a, mx, my, 1), x); t(f'pyrDown {n}', cv2.pyrDown, x); t(f'pyrUp {n}', cv2.pyrUp, x)
    t(f'sobel {n}', lambda a: cv2.Sobel(a, cv2.CV_32F, 1, 1, ksize=3), x); t(f'scharr {n}', lambda a: cv2.Scharr(a, cv2.CV_32F, 1, 0), x); t(f'laplacian {n}', lambda a: cv2.Laplacian(a, cv2.CV_32F, ksize=5), x)
    t(f'erode {n}', lambda a: cv2.erode(a, np.ones((5, 5), np.uint8)), x); t(f'dilate {n}', lambda a: cv2.dilate(a, np.ones((3, 7), np.uint8)), x); t(f'sum {n}', lambda a: np.array(cv2.sumElems(a)), x); t(f'norm {n}', lambda a: np.array([cv2.norm(a, k) for k in (1, 2, 4)]), x)
    t(f'mean, deviation {n}', lambda a: np.concatenate(cv2.meanStdDev(a)), x); t(f'flip {n}', lambda a: cv2.flip(a, -1), x); t(f'transpose {n}', cv2.transpose, x); t(f'add {n}', lambda a: cv2.add(a, a), x); t(f'absdiff {n}', lambda a: cv2.absdiff(a, cv2.flip(a, 1)), x)
    t(f'multiply {n}', lambda a: cv2.multiply(a, a, scale=0.01), x); t(f'weighted {n}', lambda a: cv2.addWeighted(a, .3, cv2.flip(a, 0), .7, 3), x); t(f'to float {n}', lambda a: cv2.normalize(a, None, 0, 1, cv2.NORM_MINMAX, cv2.CV_32F), x); t(f'compare {n}', lambda a: cv2.compare(a, cv2.flip(a, 1), cv2.CMP_GT), x)
for n, x in (('u8', A), ('f32', F), ('s16', S)):
    t(f'minMaxLoc {n}', lambda a: np.array(sum((p if isinstance(p, tuple) else (p,) for p in cv2.minMaxLoc(a)), ())), x); t(f'threshold {n}', lambda a: cv2.threshold(a, .4 if n == 'f32' else 100, 1, cv2.THRESH_BINARY)[1], x); t(f'reduce {n}', lambda a: cv2.reduce(a, 0, cv2.REDUCE_SUM, dtype=cv2.CV_32F), x); t(f'integral {n}', lambda a: cv2.integral(a), x) if n != 's16' else 0
t('median 3', lambda a: cv2.medianBlur(a, 3), A); t('median 5', lambda a: cv2.medianBlur(a, 5), A); t('bilateral', lambda a: cv2.bilateralFilter(a, 7, 30, 5), A); t('canny', lambda a: cv2.Canny(a, 60, 150), A); t('canny l2', lambda a: cv2.Canny(a, 60, 150, L2gradient=True), A)
t('adaptive', lambda a: cv2.adaptiveThreshold(a, 255, 0, 0, 11, 2), A); t('histogram', lambda a: cv2.calcHist([a], [0], None, [256], [0, 256]), A); t('equalize', cv2.equalizeHist, A); t('clahe', lambda a: cv2.createCLAHE(3, (8, 8)).apply(a), A)
t('harris', lambda a: cv2.cornerHarris(a, 3, 3, .04), A); t('min eigen', lambda a: cv2.cornerMinEigenVal(a, 3), A); t('eigen vectors', lambda a: cv2.cornerEigenValsAndVecs(a, 3, 3), A); t('good features', lambda a: cv2.goodFeaturesToTrack(a, 500, .01, 5), A)
t('template', lambda a: cv2.matchTemplate(a, A[100:164, 200:264], cv2.TM_CCOEFF_NORMED), A); t('template sq', lambda a: cv2.matchTemplate(a, A[100:112, 200:212], cv2.TM_SQDIFF), A); t('gemm', lambda a: cv2.gemm(a, a, 1, None, 0), F[:512, :512]); t('dft', cv2.dft, F[:512, :512]); t('idft', lambda a: cv2.idft(a, flags=cv2.DFT_SCALE), F[:480, :640])
for n, c in (('hsv', cv2.COLOR_BGR2HSV), ('gray', cv2.COLOR_BGR2GRAY), ('lab', cv2.COLOR_BGR2Lab), ('yuv', cv2.COLOR_BGR2YUV), ('hls', cv2.COLOR_BGR2HLS), ('luv', cv2.COLOR_BGR2Luv), ('xyz', cv2.COLOR_BGR2XYZ), ('from hsv', cv2.COLOR_HSV2BGR), ('ycrcb', cv2.COLOR_BGR2YCrCb), ('from lab', cv2.COLOR_Lab2BGR)): t(f'colour {n} u8', lambda a, c=c: cv2.cvtColor(a, c), C); t(f'colour {n} f32', lambda a, c=c: cv2.cvtColor(a, c), F3)
t('exp', cv2.exp, F * 9 - 4); t('log', cv2.log, F + .01); t('sqrt', cv2.sqrt, F); t('pow', lambda a: cv2.pow(a, 2.7), F); t('magnitude', lambda a: cv2.magnitude(a, cv2.flip(a, 1)), F); t('phase', lambda a: cv2.phase(cv2.subtract(a, .5), cv2.subtract(cv2.flip(a, 1), .5)), F); t('polar', lambda a: cv2.polarToCart(a, cv2.multiply(a, 6.))[0], F)
t('and', lambda a: cv2.bitwise_and(a, cv2.flip(a, 1)), A); t('lut', lambda a: cv2.LUT(a, np.arange(255, -1, -1, dtype=np.uint8)), A); t('inRange', lambda a: cv2.inRange(a, (20, 30, 40), (200, 210, 220)), C); t('split', lambda a: cv2.split(a)[1], C); t('border', lambda a: cv2.copyMakeBorder(a, 7, 9, 11, 13, cv2.BORDER_REFLECT), C)
t('flow lk', lambda a: cv2.calcOpticalFlowPyrLK(a, cv2.UMat(B2) if isinstance(a, cv2.UMat) else B2, np.stack(np.meshgrid(np.arange(100, 1100, 50.), np.arange(100, 800, 50.)), -1).astype(np.float32).reshape(-1, 1, 2), None)[0], A); t('flow farneback', lambda a: cv2.calcOpticalFlowFarneback(a, cv2.UMat(B2) if isinstance(a, cv2.UMat) else B2, None, .5, 3, 15, 3, 5, 1.2, 0), A)
def kp(d, f):
    def g(a):
        k = d().detect(a) if f == 0 else d().detectAndCompute(a, None)
        if f == 0: return np.array(sorted((round(p.pt[1]), round(p.pt[0]), p.response) for p in k), np.float32)
        k, e = k; e = e.get() if isinstance(e, cv2.UMat) else e; o = sorted(range(len(k)), key=lambda i: (k[i].octave, k[i].pt[1], k[i].pt[0]))
        return np.concatenate([np.array([(k[i].octave, k[i].pt[0], k[i].pt[1], k[i].angle) for i in o], np.float32), np.unpackbits(e[o], axis=1).astype(np.float32)], 1)
    return g
t('fast', kp(lambda: cv2.FastFeatureDetector_create(20), 0), A); t('fast, all', kp(lambda: cv2.FastFeatureDetector_create(20, False), 0), A); t('orb', kp(lambda: cv2.ORB_create(1000), 1), A); t('orb, second picture', kp(lambda: cv2.ORB_create(1000), 1), B2); t('orb, fast score', kp(lambda: cv2.ORB_create(1000, scoreType=cv2.ORB_FAST_SCORE), 1), A)
def matches(a):
    u = isinstance(a, cv2.UMat); o = cv2.ORB_create(1000); k1, d1 = o.detectAndCompute(a, None); k2, d2 = o.detectAndCompute(cv2.UMat(B2) if u else B2, None); m = cv2.BFMatcher(cv2.NORM_HAMMING).knnMatch(d1, d2, 2); g = [x for x, y in m if x.distance < .75 * y.distance]; return np.array([len(k1), len(k2), len(g)])
t('orb matches', matches, A)
cv2.ocl.setUseOpenCL(False); D = [cv2.ORB_create(1000).detectAndCompute(x, None)[1] for x in (A, B2)]; cv2.ocl.setUseOpenCL(True); FD = [d.astype(np.float32) for d in D]
t('matcher hamming', lambda a: np.array([(m.trainIdx, m.distance) for m in cv2.BFMatcher(cv2.NORM_HAMMING).match(a, cv2.UMat(D[1]) if isinstance(a, cv2.UMat) else D[1])]), D[0]); t('matcher l2', lambda a: np.array([(m.trainIdx, m.distance) for m in cv2.BFMatcher(cv2.NORM_L2).match(a, cv2.UMat(FD[1]) if isinstance(a, cv2.UMat) else FD[1])]), FD[0])
bad = n = 0
for name, f, a in T:
    if sys.argv[1:] and not any(name.startswith(x) for x in sys.argv[1:]): continue
    n += 1
    try:
        cv2.ocl.setUseOpenCL(False); x = np.asarray(f(*a), np.float64); cv2.ocl.setUseOpenCL(True); s = time.time(); y = f(*[cv2.UMat(v) for v in a]); y = y.get() if isinstance(y, cv2.UMat) else y; y = np.asarray(y, np.float64); s = time.time() - s
        if x.shape != y.shape: print(f'{name:32} SHAPE processor {x.shape} graphics {y.shape} {x.ravel()[:4]} {y.ravel()[:4]}'); bad += 1; continue
        d = np.abs(x - y); d[~np.isfinite(d)] = 1e30; m = d.max() if d.size else 0; e = m / max(1e-9, np.abs(x).max()); w = int((d > 0).sum())
        print(f'{name:32} {100 * w / max(1, d.size):6.2f} % differ, up to {m:.4g} ({e:.1e} of the largest) {s * 1000:.0f} ms' + ('   <<<' if e > .01 else '')); bad += e > .01
    except Exception as e: print(f'{name:32} ERROR {str(e)[:160]!r}'); bad += 1
    sys.stdout.flush()
print(n, 'functions,', bad, 'to look at')
