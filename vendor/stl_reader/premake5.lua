project "stl_reader" 
	kind "StaticLib"
	language "C++"
	
	targetdir "bin/%{cfg.buildcfg}"
	objdir "build/%{cfg.buildcfg}"
	
	files {
		"include/stl_reader/stl_reader.h",
		--Force symbols export so that .lib file is actually built
		"export.cpp"
	}

	includedirs {
		"include"
	}
