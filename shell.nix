let
  nixpkgs = builtins.fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/f4a03c008967841f2a0b3cb7c436fc6fc31671f6.tar.gz";
    sha256 = "0x9zk8y0n31hll1alqppw83lz6n0azf4ssja214lw962zgc6f9nf";
  };
  pkgs = import nixpkgs {
    config = { };
    overlays = [ ];
  };
  llvm = pkgs.llvmPackages_23;
in
pkgs.mkShell {
  packages = [
    llvm.clang
    llvm.llvm.dev
    llvm.clang-unwrapped.dev
    pkgs.cmake
    pkgs.ninja
    pkgs.python3
  ] ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux [
    pkgs.actionlint
    pkgs.buildifier
    pkgs.mypy
    pkgs.ruff
    pkgs.shellcheck
  ];

  LLVM_DIR = "${llvm.llvm.dev}/lib/cmake/llvm";
  Clang_DIR = "${llvm.clang-unwrapped.dev}/lib/cmake/clang";
}
