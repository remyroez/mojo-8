{
  description = "MOJO-8: Hardware-constrained 8-bit video & audio C11 library for fantasy consoles";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [
        "aarch64-darwin"
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = f:
        nixpkgs.lib.genAttrs supportedSystems (system:
          f {
            pkgs = import nixpkgs { inherit system; };
          });

      mkMojo8 = { pkgs, shared ? false }:
        let
          inherit (pkgs) lib;
          # Single source of truth: project(VERSION) in CMakeLists.txt.
          version = lib.head (lib.concatMap
            (line:
              let match = builtins.match " *VERSION ([0-9]+\\.[0-9]+\\.[0-9]+)" line;
              in if match == null then [ ] else match)
            (lib.splitString "\n" (builtins.readFile ./CMakeLists.txt)));
        in
        pkgs.stdenv.mkDerivation {
          pname = if shared then "mojo8-shared" else "mojo8";
          inherit version;

          # An explicit list keeps local build directories out and avoids needless rebuilds.
          src = lib.fileset.toSource {
            root = ./.;
            fileset = lib.fileset.unions [
              ./CMakeLists.txt
              ./cmake
              ./include
              ./single_header
              ./src
              ./tests
            ];
          };

          # The setup hook of ninja selects the Ninja generator.
          nativeBuildInputs = [ pkgs.cmake pkgs.ninja ];

          cmakeFlags = [
            (lib.cmakeBool "MOJO8_BUILD_SHARED" shared)
            (lib.cmakeBool "MOJO8_BUILD_EXAMPLES" false)
            (lib.cmakeBool "MOJO8_BUILD_TESTS" true)
            (lib.cmakeBool "MOJO8_INSTALL" true)
            (lib.cmakeBool "MOJO8_WARNINGS_AS_ERRORS" true)
          ];

          doCheck = true;
          checkPhase = ''
            runHook preCheck
            ctest --output-on-failure --no-tests=error
            runHook postCheck
          '';

          meta = {
            description = "Hardware-constrained 8-bit video and audio library for fantasy consoles";
            homepage = "https://github.com/remyroez/mojo-8";
            license = lib.licenses.zlib;
            platforms = lib.platforms.unix;
            pkgConfigModules = [ "mojo8" ];
          };
        };
    in
    {
      packages = forAllSystems ({ pkgs }: rec {
        default = mojo8;
        mojo8 = mkMojo8 { inherit pkgs; };
        mojo8-shared = mkMojo8 { inherit pkgs; shared = true; };
      });

      overlays.default = final: prev: {
        mojo8 = self.packages.${final.stdenv.hostPlatform.system}.mojo8;
      };

      devShells = forAllSystems ({ pkgs }: {
        default = pkgs.mkShell {
          name = "mojo-8-dev";

          packages = with pkgs; [
            cmake
            ninja
            pkg-config
            python3
            sdl3
            clang-tools
            gitleaks
          ];

          shellHook = ''
            export MOJO8_NIX_SHELL=1
          '';
        };
      });
    };
}
