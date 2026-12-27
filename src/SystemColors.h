// What the desktop says about its colours.
#pragma once
#include <QColor>

struct SystemColors {
    bool dark = true;
    // Invalid when the desktop does not provide them.
    QColor background, foreground, panel, accent;

    bool operator==(const SystemColors &o) const
    {
        return dark == o.dark && background == o.background && foreground == o.foreground
               && panel == o.panel && accent == o.accent;
    }
};

SystemColors readSystemColors();
