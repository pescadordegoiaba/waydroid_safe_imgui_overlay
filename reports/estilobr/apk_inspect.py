import logging; logging.disable(logging.CRITICAL)
from androguard.core.apk import APK
a = APK('base.apk')
print('package:', a.get_package())
print('app name:', a.get_attribute_value('application','name'))
print('main activity:', a.get_main_activity())
print('providers:', a.get_providers())
print('activities:', [x for x in a.get_activities() if 'pairip' in x.lower() or 'License' in x][:10])
print('permissions:', sorted(a.get_permissions())[:20])
