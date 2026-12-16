//I include all the necessary files for wx and Diligent because they gut compilation times

#pragma once

#include "Core/Constants.h"
#include "Core/PlatformDetection.h"

#include "stl_reader.h"
#include "microstl.h"

#include <wx/wx.h>
#include <wx/panel.h>
#include <wx/event.h>
#include <wx/dcclient.h>
#include <wx/timer.h>

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Common/interface/BasicMath.hpp"

#if defined(PLATFORM_WIN32)
	#include "Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"
	//#include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
	//Resolve Windows API macro collisions with wxWidgets
	#include <wx/msw/winundef.h>
#elif defined(PLATFORM_LINUX)
	#include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
	#include <gdk/gdkx.h>
	#include <gtk/gtk.h>
#elif defined(PLATFORM_MACOS)
	#include "Graphics/GraphicsEngineMetal/interface/EngineFactoryMtl.h"
#endif