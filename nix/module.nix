self:
{
  config,
  pkgs,
  lib,
  ...
}:
let
  cfg = config.services.durios;

  inherit (pkgs.stdenv.hostPlatform) system;
  duriosPkg = self.packages.${system}.default;

  jsonFormat = pkgs.formats.json { };
  tomlFormat = pkgs.formats.toml { };
in
{

  options.services.durios = {
    enable = lib.mkEnableOption "durios launcher daemon";

    package = lib.mkOption {
      type = lib.types.package;
      default = duriosPkg;
      defaultText = lib.literalExpression "durios";
      description = "The durios package to use";
    };

    systemd = {
      enable = lib.mkEnableOption "durios systemd integration";

      autoStart = lib.mkOption {
        type = lib.types.bool;
        default = true;
        description = "If the durios daemon should be started automatically";
      };

      environment = lib.mkOption {
        type =
          with lib.types;
          let
            valueType = attrsOf (oneOf [
              str
              int
              float
              bool
            ]);
          in
          valueType;
        default = { };
        description = "Environment variables for the durios daemon. See <https://docs.vicinae.com/launcher-window#wayland-layer-shell>";
        example = lib.literalExpression ''
          {
            USE_LAYER_SHELL=1;
            QT_SCALE_FACTOR=1.5;
          }
        '';
      };

      target = lib.mkOption {
        type = lib.types.str;
        default = "graphical-session.target";
        example = "sway-session.target";
        description = ''
          The systemd target that will automatically start the durios service.
        '';
      };
    };

    extensions = lib.mkOption {
      type = lib.types.listOf lib.types.package;
      default = [ ];
      description = ''
        List of Durios extensions to install.
        You can use the `mkDuriosExtension` function from the overlay to create extensions.
      '';
    };

    themes = lib.mkOption {
      inherit (tomlFormat) type;
      default = { };
      description = ''
        Theme settings to add to the themes folder in `~/.config/durios/themes`. See <https://docs.vicinae.com/theming/getting-started> for supported values.

        The attribute name of the theme will be the name of theme file,
      '';
      example =
        lib.literalExpression # nix
          ''
            {
              catppuccin-mocha = {
                meta = {
                  version = 1;
                  name = "Catppuccin Mocha";
                  description = "Cozy feeling with color-rich accents";
                  variant = "dark";
                  icon = "icons/catppuccin-mocha.png";
                  inherits = "durios-dark";
                };

                colors = {
                  core = {
                    background = "#1E1E2E";
                    foreground = "#CDD6F4";
                    secondary_background = "#181825";
                    border = "#313244";
                    accent = "#89B4FA";
                  };
                  accents = {
                    blue = "#89B4FA";
                    green = "#A6E3A1";
                    magenta = "#F5C2E7";
                    orange = "#FAB387";
                    purple = "#CBA6F7";
                    red = "#F38BA8";
                    yellow = "#F9E2AF";
                    cyan = "#94E2D5";
                  };
                };
              };
            }
          '';
    };

    settings = lib.mkOption {
      inherit (jsonFormat) type;
      default = { };
      description = "Settings written as JSON to `~/.config/durios/settings.json.";
      example = lib.literalExpression ''
        {
          close_on_focus_loss = true;
          consider_preedit = true;
          pop_to_root_on_close = true;
          search_files_in_root = true;
          font = {
            normal = {
              size = 12;
              normal = "Maple Nerd Font";
            };
          };
          theme = {
            light = {
              name = "durios-light";
              icon_theme = "default";
            };
            dark = {
              name = "durios-dark";
              icon_theme = "default";
            };
          };
          launcher_window = {
            opacity = 0.98;
          };
        }
      '';
    };
  };

  config = lib.mkIf cfg.enable {
    home.packages = [ cfg.package ];

    xdg =
      let
        themeFiles = lib.mapAttrs' (
          name: theme:
          lib.nameValuePair "durios/themes/${name}.toml" {
            source = tomlFormat.generate "durios-${name}-theme" theme;
          }
        ) cfg.themes;
      in
      {
        configFile = {
          "durios/settings.json" = lib.mkIf (cfg.settings != { }) {
            source = jsonFormat.generate "durios-settings" cfg.settings;
          };
        };

        dataFile =
          builtins.listToAttrs (
            builtins.map (item: {
              name = "durios/extensions/${item.name}";
              value.source = item;
            }) cfg.extensions
          )
          // themeFiles;
      };

    systemd.user.services.durios = lib.mkIf (cfg.systemd.enable) {
      Unit = {
        Description = "Durios server daemon";
        Documentation = [ "https://docs.vicinae.com" ];
        After = [ cfg.systemd.target ];
        PartOf = [ cfg.systemd.target ];
      };
      Service = {
        Environment = lib.mapAttrsToList (
          key: val:
          let
            valueStr = if lib.isBool val then (if val then "1" else "0") else toString val;
          in
          "${key}=${valueStr}"
        ) cfg.systemd.environment;
        Type = "simple";
        ExecStart = "${lib.getExe' cfg.package "durios"} server";
        Restart = "always";
        RestartSec = 5;
        KillMode = "process";
      };
      Install = lib.mkIf cfg.systemd.autoStart {
        WantedBy = [ cfg.systemd.target ];
      };
    };

  };
}
