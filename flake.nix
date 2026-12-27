{
  description = "A flake for Durios, a high-performance native launcher for Linux.";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs?ref=nixos-unstable";
    systems.url = "github:nix-systems/default";
  };

  outputs =
    {
      self,
      nixpkgs,
      systems,
    }:
    let
      inherit (nixpkgs) lib;
      forEachPkgs = f: lib.genAttrs (import systems) (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forEachPkgs (pkgs: {
        default = pkgs.callPackage ./nix/durios.nix { gcc15Stdenv = pkgs.gcc15Stdenv; };
        nix-update-script = pkgs.writeShellScriptBin "nix-update-script" ''
          OLD_API_DEPS_HASH=$(${pkgs.lib.getExe pkgs.nix} eval --raw .#packages.x86_64-linux.default.apiDeps.hash)
          OLD_EXT_MAN_DEPS_HASH=$(${pkgs.lib.getExe pkgs.nix} eval --raw .#packages.x86_64-linux.default.extensionManagerDeps.hash)

          cd typescript/api
          NEW_API_DEPS_HASH=$(${pkgs.lib.getExe pkgs.prefetch-npm-deps} package-lock.json)
          cd ../extension-manager
          NEW_EXT_MAN_DEPS_HASH=$(${pkgs.lib.getExe pkgs.prefetch-npm-deps} package-lock.json)
          cd ..

          [[ "$OLD_API_DEPS_HASH" == "$NEW_API_DEPS_HASH" ]] || { echo -e "\e[31mHash mismatch for API npm deps, please replace the value in durios.nix with '$NEW_API_DEPS_HASH'.\e[0m" >&2; exit 1;}

          [[ "$OLD_EXT_MAN_DEPS_HASH" == "$NEW_EXT_MAN_DEPS_HASH" ]] || { echo -e "\e[31mHash mismatch for extension-manager npm deps, please replace the value in durios.nix with '$NEW_EXT_MAN_DEPS_HASH'.\e[0m" >&2; exit 1;}
        '';
        mkDuriosExtension = pkgs.callPackage ./nix/mkDuriosExtension.nix { };
        mkRayCastExtension = pkgs.callPackage ./nix/mkRayCastExtension.nix { };
      });
      devShells = forEachPkgs (pkgs: {
        default = pkgs.mkShell.override { stdenv = pkgs.gcc15Stdenv; } {
          # automatically pulls nativeBuildInputs + buildInputs
          inputsFrom = [ (pkgs.callPackage ./nix/durios.nix { gcc15Stdenv = pkgs.gcc15Stdenv; }) ];
          buildInputs = [
            pkgs.ccache
          ];

          packages = with pkgs; [
            nixd
            nixfmt-rfc-style
          ];
        };
      });
      overlays.default = final: prev: {
        durios = final.callPackage ./nix/durios.nix { };
        mkDuriosExtension = prev.callPackage ./nix/mkDuriosExtension.nix { };
        mkRayCastExtension = prev.callPackage ./nix/mkRayCastExtension.nix { };
      };
      homeManagerModules.default = import ./nix/module.nix self;
    };
}
