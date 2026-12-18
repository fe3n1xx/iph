const vscode = require('vscode');
const { execFile } = require('child_process');
const fs = require('fs');
const path = require('path');

const IPH_LANG_IDS = ['iph', 'iph-header', 'iph-extension'];

/**
 * @param {vscode.ExtensionContext} context
 */
function activate(context) {
    const diagnosticCollection = vscode.languages.createDiagnosticCollection('iph');
    context.subscriptions.push(diagnosticCollection);

    let debounceTimer = null;

    function validateDocument(document) {
        if (!IPH_LANG_IDS.includes(document.languageId)) {
            return;
        }

        // Write buffer inside the document's own folder so relative #i <header.h.iph> paths resolve
        const docDir = path.dirname(document.fileName);
        let ext = path.extname(document.fileName) || '.iph';
        if (document.fileName.endsWith('.h.iph')) ext = '.h.iph';
        else if (document.fileName.endsWith('.h.ip')) ext = '.h.ip';
        else if (document.fileName.endsWith('.e.iph')) ext = '.e.iph';
        else if (document.fileName.endsWith('.e.ip')) ext = '.e.ip';

        const tmpFile = path.join(docDir, `.iph_vscode_check_${process.pid}${ext}`);

        fs.writeFile(tmpFile, document.getText(), 'utf8', (writeErr) => {
            if (writeErr) return;

            execFile('iphc', ['--check', tmpFile], (err, stdout, stderr) => {
                // Remove temporary check file immediately
                fs.unlink(tmpFile, () => {});

                const diagnostics = [];

                if (stderr) {
                    const regex = /\[Line\s+(\d+)(?:,\s*Col\s+(\d+))?\]\s*(?:Parse|Codegen)\s*Error(?:\s+at\s+'([^']+)')?:\s*(.+)/g;
                    let match;

                    while ((match = regex.exec(stderr)) !== null) {
                        const lineNum = Math.max(0, parseInt(match[1], 10) - 1);
                        const colNum = match[2] ? Math.max(0, parseInt(match[2], 10) - 1) : 0;
                        const badToken = match[3] || '';
                        const message = match[4].trim();

                        const lineText = lineNum < document.lineCount ? document.lineAt(lineNum).text : '';
                        const endCol = badToken.length > 0
                            ? Math.min(lineText.length, colNum + badToken.length)
                            : Math.max(colNum + 1, lineText.length);

                        const range = new vscode.Range(lineNum, colNum, lineNum, endCol);
                        const diag = new vscode.Diagnostic(range, message, vscode.DiagnosticSeverity.Error);
                        diag.source = 'iphc';
                        diagnostics.push(diag);
                    }
                }

                diagnosticCollection.set(document.uri, diagnostics);
            });
        });
    }

    // Validate currently active editor on startup
    if (vscode.window.activeTextEditor) {
        validateDocument(vscode.window.activeTextEditor.document);
    }

    // Validate when switching tabs
    context.subscriptions.push(
        vscode.window.onDidChangeActiveTextEditor((editor) => {
            if (editor) {
                validateDocument(editor.document);
            }
        })
    );

    // Validate live while typing (debounced 300ms)
    context.subscriptions.push(
        vscode.workspace.onDidChangeTextDocument((event) => {
            if (!IPH_LANG_IDS.includes(event.document.languageId)) return;
            clearTimeout(debounceTimer);
            debounceTimer = setTimeout(() => {
                validateDocument(event.document);
            }, 300);
        })
    );

    // Validate immediately on save
    context.subscriptions.push(
        vscode.workspace.onDidSaveTextDocument((document) => {
            validateDocument(document);
        })
    );

    // Clear diagnostics when file is closed
    context.subscriptions.push(
        vscode.workspace.onDidCloseTextDocument((document) => {
            diagnosticCollection.delete(document.uri);
        })
    );
}

function deactivate() {}

module.exports = {
    activate,
    deactivate
}