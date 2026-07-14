{
  description = "Arduino Pro Micro firmware development environment";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }: let
    system = "x86_64-linux";
    pkgs = import nixpkgs { inherit system; };
  in {
    devShells.${system}.default = pkgs.mkShell {
      buildInputs = with pkgs; [
        arduino-cli
        gnumake
        avrdude
        mermaid-cli
      ];
      
      shellHook = ''
        export ARDUINO_DIRECTORIES_DATA="$(pwd)/.arduino15"
        export ARDUINO_DIRECTORIES_USER="$(pwd)/Arduino"
        echo "Arduino CLI development environment ready."
        echo "Run 'make setup' first if you haven't installed the AVR core."
      '';
    };
  };
}
