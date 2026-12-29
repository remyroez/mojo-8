{
  description = "MOJO-8: Hardware-constrained 8-bit video & audio C11 library for fantasy consoles";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [
        "aarch64-darwin"
        "x86_64-darwin"
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = f:
        nixpkgs.lib.genAttrs supportedSystems (system:
          f {
            pkgs = import nixpkgs { inherit system; };
          });
    in
    {
      devShells = forAllSystems ({ pkgs }: {
        default = pkgs.mkShell {
          name = "mojo-8-dev";

          packages = with pkgs; [
            cmake
            ninja
            pkg-config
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
