# this flake is for building and developing rayx
#
# rayx is always built with cuda. the cuda runtime is linked statically and the driver (libcuda.so) is loaded at
# runtime, so rayx also runs on machines without an nvidia gpu or driver, and traces on the cpu there.
#
# overview of commands:
# `nix build`     # build the rayx library from source and put result in ./result (symlink to nix store): lib/ with
#                 # librayx, share/RAYX/Data with its data
# `nix develop`   # development environment (provides build tools and dependencies)
#
# usage (local):
# nix (build|develop) [path/to/rayx[#target]]
# e.g.:
# `nix build`                 # the library from the current directory
#
# usage (remote)
# `nix (build|develop) git+https://github.com/hz-b/rayx[?ref=(branchname|commithash)][#target]`
# e.g.:
# `nix build git+https://github.com/hz-b/rayx?ref=v1.2.0`   # a specific tagged release
#
# development:
# `nix develop`                 # gcc 14 with nvcc, the toolchain the package is built with
# `nix develop .#clang21`       # clang 21, without cuda (nvcc is only used with gcc)
# add -i (--ignore-environment) to build: otherwise cmake also finds libraries installed on your system, such as
# hdf5, and mixes their headers with the shell's:
# `nix develop -i .#clang21`
# build type, cuda and openmp are cmake options, e.g. in a shell:
# `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CUDA_ARCHITECTURES=native`

{
  description = "RAYX - An optics simulation software for synchrotron applications";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.05";
    self.submodules = true;
  };

  outputs = { self, nixpkgs }:
    let
      version = "1.1.0";
      supportedSystems = [ "x86_64-linux" ]; # TODO: add support for "x86_64-darwin" "aarch64-linux" "aarch64-darwin"
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
      nixpkgsFor = forAllSystems (system: import nixpkgs { inherit system; });
      unfreeNixpkgsFor = forAllSystems (system: import nixpkgs { inherit system; config.allowUnfree = true; });

      # the supported compilers. each is a dev shell of the same name, which the ci builds and tests in
      toolchainsFor = forAllSystems (system:
        let
          pkgs = nixpkgsFor.${system};
        in
        {
          # builds the packages as well
          gcc14 = {
            inherit (pkgs) stdenv;
            openmp = pkgs.llvmPackages.openmp;
            cudaPackages = unfreeNixpkgsFor.${system}.cudaPackages;
          };
          clang21 = {
            inherit (pkgs.llvmPackages_21) stdenv openmp;
            cudaPackages = null; # nvcc is only used with gcc
          };
        });
    in {
      # the rayx library
      # usage:
      # nix build
      packages = forAllSystems (system:
        let
          src = self; # ./.
          pkgs = nixpkgsFor.${system};
          inherit (toolchainsFor.${system}.gcc14) stdenv cudaPackages openmp;
        in
        rec {
          # the library, its headers' dependencies stay in the build: what cmake --install puts into a prefix, librayx
          # and its data
          rayx = stdenv.mkDerivation {
            pname = "rayx";
            inherit version src;

            nativeBuildInputs = with pkgs; [
              git
              cmake
              ninja
              cudaPackages.cuda_nvcc
              # adds /run/opengl-driver/lib to the runpath, where nixos puts libcuda.so if a driver is installed
              autoAddDriverRunpath
            ];

            buildInputs = [
              pkgs.hdf5
              openmp
              cudaPackages.cuda_cudart
              cudaPackages.cuda_cccl
            ];

            # device code for every major gpu architecture (cmake's "all-major", the default of rayx)
            configurePhase = ''
              cmake -S . -B build -G "Ninja" \
                -DCMAKE_BUILD_TYPE=Release \
                -DRAYX_ENABLE_CUDA=ON \
                -DRAYX_REQUIRE_CUDA=ON \
                -DRAYX_ENABLE_OPENMP=ON \
                -DRAYX_REQUIRE_OPENMP=ON \
                -DRAYX_ENABLE_H5=ON \
                -DRAYX_REQUIRE_H5=ON \
                -DRAYX_WERROR=OFF \
                -DRAYX_BUILD_TESTS=OFF \
                -DCMAKE_SKIP_BUILD_RPATH=ON \
                -DCMAKE_INSTALL_PREFIX=$out
            '';

            buildPhase = ''
              cmake --build build --verbose
            '';

            installPhase = ''
              runHook preInstall
              cmake --install build
              runHook postInstall
            '';

            meta.description = "rayx, a library for tracing beamlines at synchrotron light sources";
          };
          default = rayx;
        }
      );

      # development environments, one per supported compiler
      # usage:
      # nix develop
      # nix develop .#clang21
      # TODO: put this into shell.nix and reference it here, to get more compatibility with nix-direnv
      devShells = forAllSystems (system:
        let
          pkgs = nixpkgsFor.${system};
          toolchains = toolchainsFor.${system};
          inherit (nixpkgs) lib;

          # every toolchain that has cuda (gcc) uses it
          mkDevShell = toolchain:
            let
              cuda = toolchain.cudaPackages != null;
            in
            pkgs.mkShell.override { inherit (toolchain) stdenv; } {
              nativeBuildInputs = with pkgs; [
                cmake
                ninja
                git
                gdb
                valgrind
                llvmPackages.clang-tools # clangd for format.sh
                python313
                python313Packages.pip
                python313Packages.numpy
                python313Packages.h5py
                python313Packages.matplotlib
              ] ++ lib.optionals cuda [ toolchain.cudaPackages.cuda_nvcc ];

              buildInputs = [ pkgs.hdf5 toolchain.openmp ]
                ++ lib.optionals cuda (with toolchain.cudaPackages; [ cuda_cudart cuda_cccl cuda_gdb ]);

              hardeningDisable = [ "fortify" ]; # fortify warns about every unoptimized (debug) compile

              # nvcc must compile host code with the compiler of the shell
              # binaries built in the shell have no driver runpath: let them find libcuda.so on nixos. without a driver
              # rayx traces on the cpu
              shellHook = lib.optionalString cuda ''
                export CUDAHOSTCXX="$(command -v "$CXX")"
                if [ -d /run/opengl-driver/lib ]; then
                  export LD_LIBRARY_PATH="/run/opengl-driver/lib''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
                fi
              '';
            };
        in
        rec {
          gcc14 = mkDevShell toolchains.gcc14;
          clang21 = mkDevShell toolchains.clang21;
          default = gcc14;
        }
      );
    };
}
