#!/usr/bin/env python3
"""mkbundle.py OUT.bundle BUNDLE_ID PREFIX NAME:ID:LANG ... : a keyboard layout bundle the way Apple's AppleKeyboardLayouts.bundle is laid out
(Contents/Info.plist with a KLInfo_<name> dictionary per layout, Contents/Resources/<name>.keylayout).  The input source id of a layout
is PREFIX.<name> (Apple's own: com.apple.keylayout.<name>).  The .keylayout files are taken from ../layouts/."""
import os, plistlib, shutil, sys
out, bid, prefix = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
res = os.path.join(out, 'Contents', 'Resources')
os.makedirs(res, exist_ok=True)
info = {'CFBundleIdentifier': bid, 'CFBundleName': os.path.basename(out)[:-7], 'CFBundlePackageType': 'BNDL',
        'CFBundleInfoDictionaryVersion': '6.0', 'CFBundleVersion': '1', 'CFBundleShortVersionString': '1'}
for spec in sys.argv[4:]:
    name, _, lang = spec.partition(':')
    shutil.copy(os.path.join(here, '..', 'layouts', name + '.keylayout'), os.path.join(res, name + '.keylayout'))
    info['KLInfo_' + name] = {'TISInputSourceID': '%s.%s' % (prefix, name), 'TISIntendedLanguage': lang or 'en'}
with open(os.path.join(out, 'Contents', 'Info.plist'), 'wb') as f:
    plistlib.dump(info, f)
