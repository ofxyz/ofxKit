meta:
	ADDON_NAME = ofxKit
	ADDON_DESCRIPTION = ofKitty runtime
	ADDON_AUTHOR = ofKitty
	ADDON_DESCRIPTION = ofKitty runtime kit — composition-first Edit Mode overlay.
	ADDON_TAGS = "addon" "ecs" "inspector" "editor" "ofkitty" "ofxkit"
	ADDON_URL = https://github.com/ofxyz/ofxKit

common:
	ADDON_DEPENDENCIES = ofxEnTTKit ofxEnTTInspector ofxSwatches ofxImGui ofxImGuiStyle ofxImGuiFileDialog ofxImGuizmo
	ADDON_CFLAGS += -fext-numeric-literals
	ADDON_DEFINES += M_PI=3.14159265358979323846

linux64:
vs:
	# EnTT/ImGui (e.g. entity_inspector.cpp) hit MSVC C1128 without this
	ADDON_CPPFLAGS = /bigobj
msys2:
	# MinGW PE/COFF only — Linux GNU as rejects -mbig-obj
	ADDON_CFLAGS += -Wa,-mbig-obj
linuxarmv6l:
linuxarmv7l:
android/armeabi:
android/armeabi-v7a:
osx:
ios:
tvos:
emscripten:
	# ofxKit is Emscripten-compatible without additional flags.
	# ImGui multi-viewports are automatically disabled under TARGET_OPENGLES.
	# GLFW is available in Emscripten (emscripten-glfw3 layer).
	# File I/O uses Emscripten's virtual FS; add IDBFS mounting in main.cpp
	# if you need preferences/shortcuts to persist across page reloads.
