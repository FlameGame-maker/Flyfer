--I'll try to implement system specific filters and flags as I go
--But without the ability to properly test Linux and MacOS builds, implementation can be quite raw

workspace "Flyfer"
	startproject "App"

	cppdialect "C++20"

	local configs = {}
	for my_configs, _ in pairs(configs_map) do
		table.insert(configs, my_configs)
	end
	configurations(configs)
	
	--If you want to build for system different to your host one, use --os flag when running premake script
	platforms {"x86", "x86_64"}
	
	--Most build systems by default use dynamic standard library linking and are not affected by this setting
	--Might explicitly turn static runtime off for consistency
	staticruntime "off"
	
	multiprocessorcompile "On"

	
	filter "configurations:Debug"
		symbols "On"
		--Mostly just produces faster results, but rarely might result in undesirable optimizations 
		--If such cases occur, should switch this to "Off"
		optimize "Debug"
	
	filter "configurations:Profile"
		symbols "Full"
		optimize "Speed"
		
	filter "configurations:Release"
		symbols "Off"
		optimize "Speed"
		linktimeoptimization "On"
	
	
	filter "platforms:x86_64"
		architecture "x86_64"
		
	filter "platforms:x86"
		architecture "x86"
	
	filter "toolset:clang or gcc"
		--Might prove to be better than GNU LD. Testing required
		linker "LLD"
		
	filter {"toolset:clang or gcc", "system:linux"}
		--To avoid non thread-safe hooks and linker errors on Linux
		buildoptions "-pthread"
		linkoptions "-pthread"
		
	filter {}
	
	include "vendor/fast_obj"
	include "vendor/microstl"
	include "vendor/stl_reader"
	include "vendor/miniz"
	include "vendor/pugixml"
	
	include "App"