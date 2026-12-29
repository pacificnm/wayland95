# The color schemes in wayland95settings.cpp, one a line, as settings.ini
# would have them: NAME|key=#rrggbb key=#rrggbb ... (tests/run.sh look)
import re
import sys

source = open(sys.argv[1], encoding="utf-8").read()
keys = re.findall(r'"(\w+)"', re.search(r"kColorKeys\[\] = \{(.*?)\};", source, re.S).group(1))
schemes = re.search(r"kSchemes\[\] = \{(.*?)\n\};", source, re.S).group(1)
for name, colors in re.findall(r'\{"([^"]+)", "#\w+", \{(.*?)\}\}', schemes, re.S):
    print(name + "|" + " ".join(f"{k}={c}" for k, c in zip(keys, re.findall(r"#\w{6}", colors), strict=True)))
