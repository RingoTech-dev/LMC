const vscode = require("vscode");
const path = require("path");
const fs = require("fs");

function commandeLMC(context) {
  const config = vscode.workspace.getConfiguration("lmc");
  const win = process.platform === "win32";
  const q = s => `"${s}"`;

  // 1. lmc.exe choisi par l'utilisateur
  const chemin = (config.get("chemin") || "").trim().replace(/^"|"$/g, "");
  if (chemin) {
    if (!fs.existsSync(chemin)) {
      vscode.window.showErrorMessage(`LMC: cannot find ${chemin}. Check the "lmc.chemin" setting.`);
      return null;
    }
    return q(chemin);
  }
  // 2. lmc.exe livré dans l'extension
  const integre = path.join(context.extensionPath, "bin", win ? "lmc.exe" : "lmc");
  if (fs.existsSync(integre)) return q(integre);
  // 3. Sinon : Python
  let python = config.get("python");
  if (!python) python = win ? "py" : "python3";
  return `${python} ${q(path.join(context.extensionPath, "lmc.py"))}`;
}

function activate(context) {
  const cmd = vscode.commands.registerCommand("lmc.executer", async () => {
    const editeur = vscode.window.activeTextEditor;
    if (!editeur || editeur.document.languageId !== "lmc") {
      vscode.window.showWarningMessage("Open a .lmc file to run it.");
      return;
    }
    if (editeur.document.isUntitled) {
      vscode.window.showWarningMessage("Save your file first (Ctrl+S) with the .lmc extension");
      return;
    }
    await editeur.document.save();
    const commande = commandeLMC(context);
    if (!commande) return;
    let terminal = vscode.window.terminals.find(t => t.name === "LMC");
    if (!terminal) terminal = vscode.window.createTerminal("LMC");
    terminal.show();
    const prefixe = process.platform === "win32" ? "& " : "";
    terminal.sendText(`${prefixe}${commande} "${editeur.document.fileName}"`);
  });
  context.subscriptions.push(cmd);
}

function deactivate() {}
module.exports = { activate, deactivate };
