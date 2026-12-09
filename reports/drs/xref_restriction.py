import logging; logging.disable(logging.CRITICAL)
from androguard.core.dex import DEX
import zipfile
z = zipfile.ZipFile("/home/gullin/.local/share/waydroid/data/app/~~X5gqSnL5G6c-VT6XN2uPPg==/mobi.square.sr.android-WU-hNJd5A8Iw_o8ZzdugDw==/base.apk")
for dn in ['classes.dex','classes2.dex','classes3.dex','classes4.dex']:
    d = DEX(z.read(dn))
    for s in d.get_strings():
        try:
            if 'RESTRICTION' in s.get():
                print('==', dn, 'string:', repr(s.get()), 'off', hex(s.off))
        except AttributeError:
            if 'RESTRICTION' in s:
                print('==', dn, 'string:', repr(s))
