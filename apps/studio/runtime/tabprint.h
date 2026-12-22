#pragma once

#include "tabengine/TabLayout.h"

#include <QPageLayout>
#include <QString>

#include <atomic>
#include <memory>
#include <vector>

// A song on paper: laid out in pages, black on white, into a PDF, which is what
// goes to the printer too. On any thread.
struct TabPrintJob
{
    std::shared_ptr<const tabengine::Score> score;
    std::vector<int> tracks;
    tabengine::SheetView view = tabengine::SheetView::Tab;
    bool chordDiagrams = true, lyrics = true;
    bool chords = false; // not the music: the chords' diagrams, and the words with the chords over them
    double zoom = 1.0;
    QPageLayout page;    // the paper, and its margins
    int from = 1, to = 0; // the pages wanted; to 0: to the last
};

struct TabPrintResult
{
    QString error;
    int pages = 0; // in the file
    int all = 0;   // there'd be, with none left out
};

QPageLayout tabPage(const QString &size, bool landscape); // "A4", "Letter", "Legal"...; "": what's usual here
QString usualPaper();

TabPrintResult printTab(const TabPrintJob &job, const QString &path, const std::atomic_bool *cancel = nullptr);
