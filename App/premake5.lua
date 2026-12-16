project "App" 
	kind "WindowedApp"
	language "C++"
	
	targetdir "../bin/%{cfg.buildcfg}"
	objdir "../build/%{cfg.buildcfg}"
	
	files {
		"src/**.cpp",
		"src/**.h",
		"src/**.hpp"
	}

	pchheader "pch.h"
	pchsource "src/pch.cpp"

	includedirs {
		"src",

		VendorDir["Diligent"] .. "/DiligentCore",
		VendorDir["Diligent"] .. "/DiligentCore/Primitives/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Common/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Graphics/GraphicsEngine/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Graphics/GraphicsEngineD3D12/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Graphics/GraphicsEngineVk/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Graphics/GraphicsAccessories/interface",
		VendorDir["Diligent"] .. "/DiligentCore/Platforms/interface",
		VendorDir["Diligent"] .. "/DiligentTools",

		VendorDir["wxWidgets"] .. "/include",
		
		VendorDir["fatsobj"],
		VendorDir["microstl"] .. "/include",
		VendorDir["stlreader"] .. "/include/stl_reader",
		VendorDir["miniz"],
		VendorDir["pugixml"] .. "/src"
	}

	links {
		"fast_obj",
		"microstl",
		"stl_reader",
		"miniz",
		"pugixml"
	}


	local vulkan_sdk = os.getenv("VULKAN_SDK")
	
	for my_config, vendor_config in pairs(configs_map) do
		filter {"system:windows", "configurations:" .. my_config}
			libdirs {
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsEngineD3D11/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsEngineD3D12/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsEngineVulkan/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsEngineD3DBase/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsEngine/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/ShaderTools/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/Archiver/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsTools/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Graphics/GraphicsAccessories/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Platforms/Win32/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Platforms/Basic/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Common/" .. vendor_config,
				VendorDir["Diligent"] .. "/build/DiligentCore/Primitives/"  .. vendor_config
			}
	end
	
	filter "configurations:not Release"
		defines "FLYFER_DEBUG"
		
	filter "configurations:Release"
		defines "FLYFER_RELEASE"
	
	filter "system:windows"
		includedirs {
			VendorDir["Diligent"] .. "/DiligentCore/Platforms/Win32/interface"	
		}
	
		libdirs {
			VendorDir["wxWidgets"] .. "/build/lib/vc_x64_lib"
		}
		
		links {
			"Diligent-GraphicsEngineD3D11-static",
			"Diligent-GraphicsEngineD3D12-static",
			"Diligent-GraphicsEngineVk-static",
			"Diligent-GraphicsEngineD3DBase",
			"Diligent-GraphicsEngine",
			"Diligent-ShaderTools",
			"Diligent-Archiver-static",
			"Diligent-GraphicsTools",
			"Diligent-GraphicsAccessories",
			"Diligent-BasicPlatform",
			"Diligent-Win32Platform",
			"Diligent-Common",
			"Diligent-Primitives",
			"d3d11",
			"d3d12",
			"dxgi",
			"d3dcompiler",
			"dxguid",
			"comctl32",
			"rpcrt4",
			"version",
			"uxtheme",
			"shlwapi"
		}
		
		if vulkan_sdk then
			includedirs {
				vulkan_sdk .. "/Include"
			}
			libdirs {
				vulkan_sdk .. "/Lib"
			}
			links {
				"vulkan-1"
			}
		end
		
	filter {"system:windows", "configurations:Debug"}
		includedirs {
			VendorDir["wxWidgets"] .. "/build/lib/vc_x64_lib/mswud"
		}
		
		links {
			"wxmsw33ud_core",
			"wxbase33ud",
			"wxtiffd", "wxjpegd", "wxpngd", "wxzlibd"
		}


	filter {"system:windows", "configurations:not Debug"}
		includedirs {
			VendorDir["wxWidgets"] .. "/build/lib/vc_x64_lib/mswu"
		}
		
		links {
			"wxmsw33u_core",
			"wxbase33u",
			"wxtiff", "wxjpeg", "wxpng", "wxzlib"
		}


	filter {}