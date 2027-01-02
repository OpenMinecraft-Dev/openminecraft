target("openminecraft-renderer")
set_kind("static")
add_deps("openminecraft-mem", "openminecraft-geom", "openminecraft-world")
add_packages(
	"zlib",
	"shaderc",
	"glm",
	"fmt",
	"boost",
	"vulkan-hpp",
	"libsdl3",
	"opengl-headers",
	"yoga",
	"harfbuzz",
	"yaml-cpp"
)
add_files("**.cpp")
add_includedirs(path.join(os.projectdir(), "include"))
