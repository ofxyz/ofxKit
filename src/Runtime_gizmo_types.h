#pragma once

namespace ofkitty {

// 3-D transform gizmo modes — used with ofxImGuizmo (Runtime_tools.cpp).
enum class GizmoOperation { Translate, Rotate, Scale, Universal };
enum class GizmoMode      { World, Local };

} // namespace ofkitty
