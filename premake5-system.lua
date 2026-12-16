
function ensure_cmake_dependency(name, source_dir, binary_check_path, extra_cmake_args, config_type)
	if not os.isfile(binary_check_path) then
		print(string.format("[Setup] Building %s via CMake (this may take a few minutes)...", name))
		
		local build_dir = source_dir .. "/build"
		local config_cmd = string.format("cmake -B %s -S %s %s", build_dir, source_dir, extra_cmake_args)
		--"--config Relese" is only applicable to multi-config generators (like VS)
		--TODO: intercept option (_OPTIONS["cc"]) premake runs with to determine if CMAKE_BUILD_TYPE should be used
		local build_cmd = string.format("cmake --build %s --config %s --parallel", build_dir, config_type)

		local config_success, config_error, config_code = os.execute(config_cmd)
		if not config_success or (type(config_code) == "number" and config_code ~= 0) then
			error(string.format("[Error] Failed to configure %s (%s): %s", name, config_type, config_error))
		end
		
		local build_success, build_error, build_code = os.execute(build_cmd)
		if not build_success or (type(build_code) == "number" and build_code ~= 0) then
			error(string.format("[Error] Failed to build %s (%s): %s", name, config_type, build_error))
		end
	else
		print(string.format("[Setup] Found pre-built %s. Building skipped.", name))
	end
end


configs_map = {}
configs_map["Debug"] = "Debug"
--wxWidgets names it's RelWithDebInfo files exactly as Release files, should be considered when implementing build automation
configs_map["Profile"] = "RelWithDebInfo"
configs_map["Release"] = "Release"

local DiligentLocation = "vendor/DiligentEngine"
local wxWidgetsLocation = "vendor/wxWidgets"

--CMAKE_INTERPROCEDURAL_OPTIMIZATION=ON for Release configurations?
if os.target() == "windows" then
	local processed = {}
	for _, vendor_config in pairs(configs_map) do
		if not processed[vendor_config] then
			--DILIGENT_BUILD_FX - usefulness is to be determined
			--DILIGENT_DEAR_IMGUI_PATH - might be usefull when implementing slices preview
			ensure_cmake_dependency(
				"DiligentEngine", 
				DiligentLocation,
				DiligentLocation .. "/build/DiligentCore/Graphics/GraphicsEngine/" .. "Release" .. "/Diligent-GraphicsEngine.lib",
				"-DDILIGENT_BUILD_SAMPLES=OFF -DDILIGENT_BUILD_DEMOS=OFF -DDILIGENT_BUILD_TESTS=NO -DDILIGENT_NO_WEBGPU=YES"
			)
			--cmake -B vendor/DiligentEngine/build -S vendor/DiligentEngine -DDILIGENT_BUILD_SAMPLES=OFF -DDILIGENT_BUILD_DEMOS=OFF -DDILIGENT_BUILD_TESTS=NO -DDILIGENT_NO_WEBGPU=YES
			--cmake -B vendor/wxWidgets/build -S vendor/wxWidgets -DwxBUILD_SHARED=OFF -DwxBUILD_SAMPLES=OFF -DwxBUILD_TESTS=OFF -DwxBUILD_DEMOS=OFF -DwxUSE_GUI=ON -DwxBUILD_PRECOMP=OFF -DwxUSE_XRC=ON -DwxUSE_XML=ON
			--cmake -B vendor/oneTBB/build -S vendor/oneTBB -DTBB_VERIFY_DEPENDENCY_SIGNATURE=ON
			--cmake --build vendor/DiligentEngine/build --config DEBUG --parallel
			--cmake --build vendor/wxWidgets/build --config DEBUG --parallel
			--cmake --install vendor/DiligenEngine/build --config DEBUG --prefix vendor/DiligentEngine/DEBUG
			--cmake --install vendor/DiligenEngine/build --config RELWITHDEBINFO --prefix vendor/DiligentEngine/RELWITHDEBINFO
			--cmake --install vendor/DiligenEngine/build --config RELEASE --prefix vendor/DiligentEngine/RELEASE	
			processed[vendor_config] = true;
		end
	end
	
	--wxBUILD_PRECOMP=OFF: No need for precompiled headers as it gets compiled once for each configuration
	--wxBUILD_MONOLITHIC=OFF: Monolithic notorious for causing linker issues with static builds
	ensure_cmake_dependency(
		"wxWidgets",
		wxWidgetsLocation,
		wxWidgetsLocation .. "/build/lib/vc_x64_lib/wxbase33u.lib",			
		"-DwxBUILD_SHARED=OFF -DwxBUILD_SAMPLES=OFF -DwxBUILD_TESTS=OFF -DwxBUILD_DEMOS=OFF -DwxUSE_GUI=ON -DwxBUILD_PRECOMP=OFF -DwxUSE_XRC=ON -DwxUSE_XML=ON"
	)
end



--Don't need to worry about Linux for now
--[[
elseif os.target() == "linux" then
	--Checking for GTX as wxWidgets on Linux relies on it
	if os.execute("pkg-config --exists gtk+-3.0") ~= 0 then
		error("\n[Error] wxWidgets requires GTK3. Please run \"sudo apt install libgtk-3-dev libvulkan-dev\" or otherwise resolve dependency\n")
	end

	ensure_cmake_dependency(
		"DiligentEngine", 
		DiligentLocation,
		DiligentLocation .. "/build/lib/libDiligent-Common.a",
		"-DDILIGENT_BUILD_SAMPLES=OFF -DDILIGENT_BUILD_DEMOS=OFF"
	)
	ensure_cmake_dependency(
		"wxWidgets",
		wxWidgetsLocation,
		wxWidgetsLocation .. "/build/lib/libwx_baseu-3.2.a",
		"-DwxUSE_GUI=ON -DwxBUILD_SHARED=OFF -DwxBUILD_SAMPLES=OFF -DwxBUILD_TESTS=OFF"
	)
end
--]]


--MacOS have a couple of signifficant differences that require putting it's support down for now:
--1) Diligent's Metal API is blocked behind commercial license, so I would have to rely on translation layer (like MoltenVK) or older OpenGL versions
--2) I don't have ant of Apple's products, so I can't even test it


VendorDir = {}
VendorDir["Diligent"] = "%{wks.location}/vendor/DiligentEngine"
VendorDir["wxWidgets"] = "%{wks.location}/vendor/wxWidgets"
VendorDir["fatsobj"] = "%{wks.location}/vendor/fast_obj"
VendorDir["microstl"] = "%{wks.location}/vendor/microstl"
VendorDir["stlreader"] = "%{wks.location}/vendor/stl_reader"
VendorDir["miniz"] = "%{wks.location}/vendor/miniz"
VendorDir["pugixml"] = "%{wks.location}/vendor/pugixml"
