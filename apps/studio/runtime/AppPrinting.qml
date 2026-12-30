import QtQuick
import Win95Ui

// Print, from asking to paper: the Print window (AppPrintWindow), then what
// `toPdf(path, how, done)` makes goes to the printer, or stays a PDF file
// where the person says. A TabPlayer's music, a DataGrid's rows and a form's
// reports all print through it.
//
// run({ form, title: "Print", what (the job's name), fileName, options, toPdf }, done)
//   -> a Promise too: { ok, cancelled, error, pages, path, printer }
Item {
    id: printing

    property var window: null
    // "a.pdf" for a file, from a title
    function fileNameOf(text, otherwise) { return (String(text || "").replace(/[\/\x00-\x1f]/g, "_").trim() || otherwise) + ".pdf"; }

    function run(job, done) {
        var app = job.form && job.form.app ? job.form.app : null, options = job.options || {};
        return new Promise(function (resolve) {
            function end(r) {
                resolve(r);
                if (typeof done === "function")
                    done(r);
                else if (!r.ok && !r.cancelled && app)
                    app.msgBox(r.error, job.title, "error", ["OK"]);
            }
            function failed(error) { end({ ok: false, cancelled: false, error: error, pages: 0, path: "", printer: "" }); }
            function cancelled() { end({ ok: false, cancelled: true, error: "cancelled", pages: 0, path: "", printer: "" }); }
            function intoFile(how) {
                app.chooseSaveFile({ title: job.title, name: job.fileName, suffix: "pdf", filters: ["PDF files (*.pdf)"] }, function (path) {
                    if (path === "")
                        cancelled();
                    else
                        job.toPdf(path, how, function (r) { end(Object.assign({ cancelled: false, printer: "" }, r)); });
                });
            }
            if (job.error || !app) {
                failed(job.error || "There's nothing to print.");
                return;
            }
            if (app.testing) { // (nothing is printed: Test.choose says where its pages go)
                intoFile(options);
                return;
            }
            if (window) {
                window.requestActivate();
                cancelled();
                return;
            }
            window = dialog.createObject(printing, { title: job.title, landscape: !!options.landscape, what: job.what, transientParent: job.form });
            window.answered.connect(function (choice) {
                window.destroy();
                window = null;
                if (choice === null) {
                    cancelled();
                    return;
                }
                var how = Object.assign({}, options, { from: choice.from, to: choice.to, paper: choice.paper, landscape: choice.landscape });
                if (choice.printer === "") {
                    intoFile(how);
                    return;
                }
                var file = printers.temporaryFile();
                job.toPdf(file, how, function (r) {
                    function told(ok, error) { end({ ok: ok, cancelled: false, error: error, pages: ok ? r.pages : 0, path: "", printer: choice.printer }); }
                    if (!r.ok) {
                        printers.removeFile(file);
                        told(false, r.error);
                        return;
                    }
                    function sent(ok, error) {
                        printers.sent.disconnect(sent);
                        printers.removeFile(file);
                        told(ok, ok ? "" : choice.printer + ": " + error);
                    }
                    printers.sent.connect(sent);
                    printers.print(file, choice.printer, choice.copies, choice.paper, String(job.what));
                });
            });
            window.visible = true;
        });
    }
    // a report's pages into a PDF (reportprint.h)
    function report(path, report, how) {
        path = String(path || "").trim().replace(/^file:\/\//, "");
        if (path.charAt(0) === "~")
            path = Win95Fs.homePath() + path.substring(1);
        return printers.report(path, report, how || {});
    }

    PrinterList { id: printers }
    Component { id: dialog; AppPrintWindow { printers: printers } }
}
