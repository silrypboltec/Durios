{
  pkgs ? import <nixpkgs> { },
}:
{
  durios = pkgs.callPackage ./nix/durios.nix { };
}
