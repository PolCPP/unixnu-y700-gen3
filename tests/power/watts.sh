#!/bin/zsh
# watts.sh SETTLE S   ON the tablet, no root: S seconds of kern.tb321fu_power after SETTLE seconds, one line of numbers for consumers.py:
# readings, mean mW, median mW, spread, port mW, battery mW, charge moved uAh, cores' idle entries a second (0 unknown)
sleep ${1:-4}
for ((i = 0; i <= ${2:-11}; i++)); do sysctl -n kern.tb321fu_power || exit 1; sleep 1; done | awk '
{ gsub(",", ""); r = w = p = b = c = ""; for (i = 1; i < NF; i++) { if ($i == "round") r = $(i + 1); if ($i == "sum") w = $(i + 1); if ($i == "port") p = $(i + 5); if ($i == "battery") b = $(i + 5); if ($i == "charge") c = $(i + 1) }
  if (w == "" || r == last) next; last = r; if (!n) first = c; v[n++] = w + 0; x += w; y += w * w; pp += p; bb += b; end = c }
END { if (!n) { print "none"; exit }; for (i = 1; i < n; i++) for (j = i; j > 0 && v[j] < v[j - 1]; j--) { t = v[j]; v[j] = v[j - 1]; v[j - 1] = t }
  m = n % 2 ? v[int(n / 2)] : (v[n / 2 - 1] + v[n / 2]) / 2; a = x / n; s = y / n - a * a; printf "%d %.0f %.0f %.0f %.0f %.0f %d\n", n, a, m, sqrt(s > 0 ? s : 0), pp / n, bb / n, end - first }'
