#pragma once
#include "command-controller.hpp"
#include "command-database.hpp"
#include "navigation-controller.hpp"
#include "service-registry.hpp"
#include "services/toast/toast-service.hpp"
#include "single-view-command-context.hpp"
#include <qprocess.h>

class WayRunnerCommand : public BuiltinCallbackCommand {
  QString id() const override { return "run"; }
  QString name() const override { return "Run Command (GSK_RENDERER=gl)"; }
  QString description() const override { return "Run a shell command with GSK_RENDERER=gl"; }
  std::vector<QString> keywords() const override { return {"wayrunner", "gtk"}; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("terminal").setBackgroundTint(SemanticColor::Green);
  }

  std::vector<CommandArgument> arguments() const override {
    return {CommandArgument{
        .name = "command", .type = CommandArgument::Text, .placeholder = "Command", .required = true}};
  }

  void execute(CommandController *ctrl) const override {
    auto ctx = ctrl->context();
    auto args = ctrl->launchProps().arguments;
    const QString command = args.empty() ? QString() : args.front().second.trimmed();

    if (command.isEmpty()) {
      ctx->services->toastService()->failure("Please provide a command to run");
      return;
    }

    auto env = QProcessEnvironment::systemEnvironment();
    QProcess process;

    env.insert("GSK_RENDERER", "gl");
    process.setProcessEnvironment(env);
    process.setProgram("/bin/sh");
    process.setArguments({"-c", command});
    process.setWorkingDirectory(QDir::homePath());
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());

    if (!process.startDetached()) {
      ctx->services->toastService()->failure("Failed to start command");
      return;
    }

    ctx->navigation->showHud(QString("Running '%1' with GSK_RENDERER=gl").arg(command));
  }
};

class WayRunnerExtension : public BuiltinCommandRepository {
public:
  QString id() const override { return "wayrunner"; }
  QString displayName() const override { return "WayRunner"; }
  QString description() const override { return "Run commands with GSK_RENDERER=gl"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("terminal").setBackgroundTint(SemanticColor::Green);
  }

  WayRunnerExtension() { registerCommand<WayRunnerCommand>(); }
};
