import re
from conan import ConanFile
from conan.tools.files import copy, load
from conan.tools.cmake import CMakeToolchain, CMakeDeps


class ArffFilesConan(ConanFile):
    name = "arff-files"
    description = "Header-only library to read ARFF (Attribute-Relation \
        File Format) files and return STL vectors with the data read."
    url = "https://github.com/rmontanana/ArffFiles"
    license = "MIT"
    homepage = "https://github.com/rmontanana/ArffFiles"
    topics = ("arff", "data-processing", "file-parsing", "header-only", "cpp17")
    no_copy_source = True
    exports_sources = (
        "include/*",
        "LICENSE",
        "README.md",
        "CMakeLists.txt",
        "config/*",
        "cmake/*",
    )
    package_type = "header-library"
    settings = "build_type", "compiler", "arch", "os"

    def set_version(self):
        # CMakeLists.txt is the single source of truth for the version. The
        # pattern is anchored on project(...) so that cmake_minimum_required's
        # own VERSION keyword can never be picked up by mistake.
        content = load(self, "CMakeLists.txt")
        match = re.search(
            r"project\s*\([^\)]*VERSION\s+(\d+\.\d+\.\d+)",
            content,
            re.IGNORECASE | re.DOTALL,
        )
        if not match:
            raise Exception("Could not read the version from CMakeLists.txt")
        self.version = match.group(1)

    def build_requirements(self):
        self.tool_requires("cmake/[>=3.15]")
        self.test_requires("catch2/3.8.1")

    def layout(self):
        # Only use cmake_layout for conan packaging, not for development builds
        # This can be detected by checking if we're in a conan cache folder
        if (
            hasattr(self, "folders")
            and hasattr(self.folders, "base_build")
            and self.folders.base_build
            and ".conan2" in self.folders.base_build
        ):
            from conan.tools.cmake import cmake_layout

            cmake_layout(self)

    def generate(self):
        # Generate CMake toolchain file
        tc = CMakeToolchain(self)
        tc.generate()

        # Generate CMake dependencies file (needed for test requirements like catch2)
        deps = CMakeDeps(self)
        deps.generate()

    def build(self):
        # Use CMake to generate the config file through existing config system
        from conan.tools.cmake import CMake

        cmake = CMake(self)
        # Configure with minimal options - just enough to generate the config file
        cmake.configure(
            build_script_folder=None,
            cli_args=["-DENABLE_TESTING=OFF", "-DCODE_COVERAGE=OFF"],
        )
        # No need to build anything, just configure to generate the config file

    def package(self):
        # Copy the modular headers, preserving the ArffFiles/ subdirectory layout
        copy(
            self,
            "ArffFiles/*.hpp",
            src=f"{self.source_folder}/include",
            dst=f"{self.package_folder}/include",
            keep_path=True,
        )
        # Copy the generated config file alongside the headers (include root)
        copy(
            self,
            "arffFiles_config.h",
            src=f"{self.build_folder}/configured_files/include",
            dst=f"{self.package_folder}/include",
            keep_path=False,
        )
        # Copy license and readme for package documentation
        copy(
            self,
            "LICENSE",
            src=self.source_folder,
            dst=self.package_folder,
            keep_path=False,
        )
        copy(
            self,
            "README.md",
            src=self.source_folder,
            dst=self.package_folder,
            keep_path=False,
        )

    def package_info(self):
        # Header-only library configuration
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
        # Headers live under <package>/include (with the ArffFiles/ subfolder)
        self.cpp_info.includedirs = ["include"]
