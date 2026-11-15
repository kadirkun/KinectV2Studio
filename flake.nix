{
  description = "KinectV2Studio — Kinect v2 (Xbox One) capture environment built on libfreenect2";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f system);

      # CUDA is unfree, so the CUDA variants need a nixpkgs instance that
      # allows it. Kept narrow: only packages whose licences are all the CUDA
      # EULA are allowed. (A name list broke whenever nixpkgs renamed CUDA
      # packages, e.g. cuda_cccl -> cccl, libnvvm, cuda_crt.)
      pkgsFor = system: import nixpkgs {
        inherit system;
        config.allowUnfreePredicate = pkg:
          builtins.all (l: (l.shortName or "") == "CUDA EULA")
            (nixpkgs.lib.toList (pkg.meta.license or [ ]));
      };
    in
    {
      overlays.default = final: prev: {
        libfreenect2 = final.callPackage self.lib.libfreenect2 { };
      };

      # Exposed so the derivation can be reused via callPackage elsewhere.
      lib.libfreenect2 =
        { lib
        , stdenv
        , fetchFromGitHub
        , fetchurl
        , cmake
        , pkg-config
        , libusb1
        , libjpeg_turbo
        , glfw
        , libGL
        , libglvnd
        , libva
        , ocl-icd
        , opencl-headers
        , cudaPackages
        , enableOpenCL ? true
        , enableCUDA ? false
        # VA-API hardware JPEG decoding for the colour stream. Harmless to leave
        # on — libfreenect2 falls back to TurboJPEG — but some drivers log
        # "invalid VAImageFormat" on every start. Turn it off to silence that.
        , enableVAAPI ? true
        # Compute capabilities to emit PTX/SASS for. 89 = Ada (RTX 40-series).
        , cudaArchitectures ? "75;86;89"
        }:

        let
          # libfreenect2's .cu kernels include <helper_math.h>, which NVIDIA
          # moved out of the toolkit into the separate cuda-samples repo after
          # CUDA 11. Drop the header into the source tree so nvcc can find it.
          helperMath = fetchurl {
            url = "https://raw.githubusercontent.com/NVIDIA/cuda-samples/v11.8/Common/helper_math.h";
            hash = "sha256-sOXh4glg2/ZIkdnBV4tMaYctkmBj66QIGmzp3z2u4SQ=";
          };
        in
        stdenv.mkDerivation (finalAttrs: {
          pname = "libfreenect2";
          version = "0.2.1";

          src = fetchFromGitHub {
            owner = "OpenKinect";
            repo = "libfreenect2";
            rev = "v${finalAttrs.version}";
            hash = "sha256-v+NQiR9LTQOwr1kgVpGmFSSemiPw4rmdQE/B6ycoLpU=";
          };

          nativeBuildInputs = [ cmake pkg-config ]
            ++ lib.optionals enableCUDA [ cudaPackages.cuda_nvcc ];

          buildInputs = [
            libusb1
            libjpeg_turbo
            glfw
            libGL
            libglvnd
          ]
          ++ lib.optional enableVAAPI libva
          ++ lib.optionals enableOpenCL [ ocl-icd opencl-headers ]
          ++ lib.optionals enableCUDA [ cudaPackages.cuda_cudart ];

          postPatch = ''
            # Upstream is unmaintained and still asks for CMake 2.8, which
            # CMake >= 4 refuses outright.
            for f in CMakeLists.txt examples/CMakeLists.txt; do
              substituteInPlace "$f" \
                --replace-fail "CMAKE_MINIMUM_REQUIRED(VERSION 2.8.12.1)" \
                               "CMAKE_MINIMUM_REQUIRED(VERSION 3.10)"
            done

            # Modern OpenCL headers define CL_ICDL_VERSION as a macro, which
            # collides with libfreenect2's identically-valued local constant.
            for f in src/opencl_depth_packet_processor.cpp \
                     src/opencl_kde_depth_packet_processor.cpp; do
              substituteInPlace "$f" \
                --replace-fail "    const int CL_ICDL_VERSION = 2;" \
                               "#ifndef CL_ICDL_VERSION
    const int CL_ICDL_VERSION = 2;
#endif"
            done

            # Upstream only installs the Protonect demo on Windows.
            substituteInPlace examples/CMakeLists.txt \
              --replace-fail "IF(WIN32)
  INSTALL(TARGETS Protonect DESTINATION bin)" "INSTALL(TARGETS Protonect DESTINATION bin)
IF(WIN32)"
          '' + lib.optionalString enableCUDA ''
            cp ${helperMath} include/helper_math.h

            # Replace the legacy FindCUDA/CUDA_COMPILE path (the FindCUDA
            # module was removed in CMake 4) with first-class CUDA language
            # support.
            substituteInPlace CMakeLists.txt \
              --replace-fail 'IF(ENABLE_CUDA)
  FIND_PACKAGE(CUDA)' 'IF(ENABLE_CUDA)
  ENABLE_LANGUAGE(CUDA)
  FIND_PACKAGE(CUDAToolkit REQUIRED)
  SET(LIBFREENECT2_WITH_CUDA_SUPPORT 1)
  SET(HAVE_CUDA yes)
  SET(CMAKE_CUDA_STANDARD 17)
  SET(CMAKE_CUDA_STANDARD_REQUIRED ON)
  ADD_COMPILE_OPTIONS("$<$<COMPILE_LANGUAGE:CUDA>:--use_fast_math>")
  LIST(APPEND SOURCES
    src/cuda_depth_packet_processor.cu
    src/cuda_kde_depth_packet_processor.cu
  )
  LIST(APPEND LIBRARIES CUDA::cudart)
ENDIF()
IF(FALSE)
  FIND_PACKAGE(CUDA)'
          '';

          cmakeFlags = [
            (lib.cmakeBool "ENABLE_CXX11" true)
            (lib.cmakeBool "ENABLE_OPENGL" true)
            (lib.cmakeBool "ENABLE_VAAPI" enableVAAPI)
            (lib.cmakeBool "ENABLE_TEGRAJPEG" false)
            (lib.cmakeBool "BUILD_OPENNI2_DRIVER" false)
            (lib.cmakeBool "BUILD_EXAMPLES" true)
            (lib.cmakeBool "ENABLE_OPENCL" enableOpenCL)
            (lib.cmakeBool "ENABLE_CUDA" enableCUDA)
            (lib.cmakeFeature "CMAKE_INSTALL_RPATH" "${placeholder "out"}/lib")
          ] ++ lib.optionals enableCUDA [
            (lib.cmakeFeature "CMAKE_CUDA_ARCHITECTURES" cudaArchitectures)
          ];

          postInstall = ''
            install -Dm444 $src/platform/linux/udev/90-kinect2.rules \
              -t $out/lib/udev/rules.d
          '';

          meta = {
            description = "Open source driver for the Kinect for Windows v2 (Xbox One) sensor";
            homepage = "https://github.com/OpenKinect/libfreenect2";
            license = with lib.licenses; [ asl20 gpl2Only ];
            platforms = lib.platforms.linux;
            mainProgram = "Protonect";
          };
        });

      packages = forAllSystems (system:
        let
          pkgs = pkgsFor system;
          libfreenect2 = pkgs.callPackage self.lib.libfreenect2 { };
        in
        {
          default = libfreenect2;
          inherit libfreenect2;
          libfreenect2-cuda = pkgs.callPackage self.lib.libfreenect2 {
            enableCUDA = true;
            stdenv = pkgs.cudaPackages.backendStdenv;
          };

          # The viewer + exporter from this repo. The build sandbox has no
          # network, so CMake's FetchContent gets Dear ImGui from the store.
          kinect-viewer = pkgs.stdenv.mkDerivation {
            pname = "kinect-viewer";
            version = "0.1.0";
            src = self;

            nativeBuildInputs = with pkgs; [ cmake ninja pkg-config ];
            buildInputs = with pkgs; [ libfreenect2 opencv glfw libGL ];

            cmakeFlags = [
              (pkgs.lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_IMGUI" "${pkgs.fetchFromGitHub {
                owner = "ocornut";
                repo = "imgui";
                rev = "v1.93.0"; # keep in sync with GIT_TAG in CMakeLists.txt
                hash = "sha256-SSrZe05l78C2nea80JmK6Xc8VPYdnRkrOVXG1sYo2VE=";
              }}")
            ];

            meta = {
              description = "Kinect v2 viewer, recorder and dataset exporter";
              platforms = pkgs.lib.platforms.linux;
              mainProgram = "kinect_viewer";
            };
          };
        });

      apps = forAllSystems (system: {
        default = {
          type = "app";
          program = nixpkgs.lib.getExe self.packages.${system}.kinect-viewer;
        };
      });

      devShells = forAllSystems (system:
        let
          pkgs = pkgsFor system;
          mkShell = { cuda ? false }:
            let
              libfreenect2 =
                if cuda then self.packages.${system}.libfreenect2-cuda
                else self.packages.${system}.libfreenect2;
            in
            pkgs.mkShell {
              name = "kinectv2studio${nixpkgs.lib.optionalString cuda "-cuda"}";

              packages = with pkgs; [
                # C++ toolchain
                cmake
                ninja
                pkg-config
                gdb
                clang-tools # clangd / clang-format

                # Kinect v2
                libfreenect2
                libusb1
                usbutils # lsusb, for checking the sensor enumerated

                # Viewer / capture deps
                opencv
                glfw
                libGL
                libglvnd
                libjpeg_turbo
                libva
              ]
              ++ nixpkgs.lib.optionals (!cuda) [
                # OpenCL depth pipeline. ocl-icd dispatches to whatever ICD the
                # host advertises in /etc/OpenCL/vendors (NixOS:
                # hardware.graphics.extraPackages).
                ocl-icd
                opencl-headers
                clinfo
              ]
              ++ nixpkgs.lib.optionals cuda (with pkgs.cudaPackages; [
                cuda_nvcc
                cuda_cudart
              ]);

              shellHook = ''
                echo "KinectV2Studio dev shell${nixpkgs.lib.optionalString cuda " (CUDA)"}"
                echo "  libfreenect2 : ${libfreenect2}"
                echo "  Protonect    : ${libfreenect2}/bin/Protonect ${
                  if cuda then "cuda" else "cl"
                }"
                echo
                echo "If Protonect reports 'no device connected', the udev rules are"
                echo "probably missing — see nixosModules.kinectv2 in flake.nix."
              '';
            };
        in
        {
          default = mkShell { };
          cuda = mkShell { cuda = true; };
        });

      # Import into configuration.nix to get non-root access to the sensor:
      #
      #   imports = [ inputs.kinectv2studio.nixosModules.kinectv2 ];
      #
      nixosModules.kinectv2 = { config, lib, pkgs, ... }:
        let
          cfg = config.hardware.kinectv2;
        in
        {
          options.hardware.kinectv2 = {
            enable = lib.mkEnableOption "Kinect v2 (Xbox One) sensor support";

            package = lib.mkOption {
              type = lib.types.package;
              default = self.packages.${pkgs.stdenv.hostPlatform.system}.libfreenect2;
              defaultText = lib.literalExpression "libfreenect2";
              description = "libfreenect2 build to install system-wide.";
            };

            usbfsMemoryMB = lib.mkOption {
              type = lib.types.int;
              default = 1000;
              description = ''
                USB filesystem buffer size, in MB. The kernel default of 16 is
                too small for the Kinect v2's isochronous depth + colour
                streams and shows up as dropped frames.
              '';
            };

            group = lib.mkOption {
              type = lib.types.nullOr lib.types.str;
              default = null;
              example = "plugdev";
              description = ''
                If set, the sensor's USB interfaces are owned by this group with
                mode 0660 instead of being world-writable (0666). The group must
                exist and your user must be a member of it.
              '';
            };
          };

          config = lib.mkIf cfg.enable {
            environment.systemPackages = [ cfg.package ];

            services.udev.extraRules =
              let
                # 02c4/02d8 = Kinect v2 sensor, 02d9 = Kinect v2 hub firmware.
                products = [ "02c4" "02d8" "02d9" ];
                perms =
                  if cfg.group == null
                  then ''MODE="0666"''
                  else ''MODE="0660", GROUP="${cfg.group}"'';
                rule = product:
                  ''SUBSYSTEM=="usb", ATTR{idVendor}=="045e", ATTR{idProduct}=="${product}", ${perms}'';
              in
              lib.concatMapStringsSep "\n" rule products + "\n";

            # The Kinect v2 saturates a USB 3.0 controller; the kernel's default
            # 16 MB URB memory limit causes dropped frames. usbcore is built
            # into the kernel on NixOS (modinfo reports "(builtin)"), so
            # modprobe.d options are silently ignored — this has to go on the
            # kernel command line, and therefore needs a reboot to take effect.
            boot.kernelParams =
              [ "usbcore.usbfs_memory_mb=${toString cfg.usbfsMemoryMB}" ];
          };
        };
    };
}
