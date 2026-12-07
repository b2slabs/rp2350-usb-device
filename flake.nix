{
  description = "RP2350 USB vendor device firmware dev shell";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
    in {
      devShells.${system}.default = pkgs.mkShell {
        packages = [
          pkgs.gcc-arm-embedded
          pkgs.cmake
          pkgs.ninja
          pkgs.picotool
          pkgs.python3
        ];

        # Resolved via shellHook (not a Nix path literal) so this works
        # regardless of flake purity/store-copy semantics - it's just the
        # pico-sdk git submodule checked out next to this flake.
        shellHook = ''
          export PICO_SDK_PATH="$(pwd)/firmware/lib/pico-sdk"
        '';
      };
    };
}
