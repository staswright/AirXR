"""Check headset discovery using the installed game's OpenXR loader, without starting the game."""
import ctypes as c
import os
import sys
from pathlib import Path

class App(c.Structure):
    _fields_ = [('name', c.c_char*128), ('version', c.c_uint32),
                ('engine', c.c_char*128), ('engine_version', c.c_uint32), ('api', c.c_uint64)]

class Create(c.Structure):
    _fields_ = [('type', c.c_int), ('next', c.c_void_p), ('flags', c.c_uint64),
                ('app', App), ('layers', c.c_uint32), ('layer_names', c.c_void_p),
                ('extensions', c.c_uint32), ('extension_names', c.c_void_p)]

class System(c.Structure):
    _fields_ = [('type', c.c_int), ('next', c.c_void_p), ('form', c.c_int)]

class Properties(c.Structure):
    _fields_ = [('type', c.c_int), ('next', c.c_void_p), ('id', c.c_uint64),
                ('vendor', c.c_uint32), ('name', c.c_char*256), ('graphics', c.c_uint32*3),
                ('orientation', c.c_uint32), ('position', c.c_uint32)]

root = Path(os.environ['ProgramFiles']) / 'Roberts Space Industries/StarCitizen'
if '--steam' in sys.argv:
    os.environ['XR_RUNTIME_JSON'] = str(Path(os.environ['ProgramFiles(x86)']) /
        'Steam/steamapps/common/SteamVR/steamxr_win64.json')
xr = c.WinDLL(str(root / 'LIVE/Bin64/openxr_loader.dll'))
instance = c.c_void_p()
info = Create(3,None,0,App(b'Air XR diagnostic',1,b'',0,1<<48))
result = xr.xrCreateInstance(c.byref(info),c.byref(instance))
print('xrCreateInstance', result)
if result: sys.exit(1)
try:
    system = c.c_uint64()
    result = xr.xrGetSystem(instance,c.byref(System(4,None,1)),c.byref(system))
    print('xrGetSystem',result)
    if result: sys.exit(2)
    props = Properties(5)
    result = xr.xrGetSystemProperties(instance,system,c.byref(props))
    print('xrGetSystemProperties',result,props.name, 'orientation', props.orientation)
    if result or not props.orientation: sys.exit(3)
finally:
    xr.xrDestroyInstance(instance)
