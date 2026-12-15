#pragma once
#include <QtWidgets>
namespace Theme {
enum class Mode { Light, Dark };
Mode currentMode();
bool isDark();
bool isPaperExport();
class PaperExportScope {
    bool previous = false;
public:
    PaperExportScope();
    ~PaperExportScope();
    PaperExportScope(const PaperExportScope &) = delete;
    PaperExportScope &operator=(const PaperExportScope &) = delete;
};
void ensureInitialized();
void apply(Mode mode = Mode::Light);
void toggle();
void applyWindowFrame(QWidget *window);
QIcon icon(const QString &name);
QFileIconProvider *fileIcons();
}
