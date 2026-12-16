project "microstl" 
	kind "StaticLib"
	language "C++"
	
	targetdir "bin/%{cfg.buildcfg}"
	objdir "build/%{cfg.buildcfg}"
	
	files {
		"include/*",
		--Force symbols export so that .lib file is actually built
		"export.cpp"
	}

	includedirs {
		"include"
	}
