#include "editor.h"
#include "theme.h"
#include <cmath>

namespace {
QString s(const char *value) { return QString::fromUtf8(value); }

QTextListFormat::Style toQtStyle(NoteListStyle style) {
    switch (style) {
    case NoteListStyle::Circle:     return QTextListFormat::ListCircle;
    case NoteListStyle::Square:     return QTextListFormat::ListSquare;
    case NoteListStyle::Decimal:    return QTextListFormat::ListDecimal;
    case NoteListStyle::LowerAlpha: return QTextListFormat::ListLowerAlpha;
    case NoteListStyle::UpperAlpha: return QTextListFormat::ListUpperAlpha;
    case NoteListStyle::LowerRoman: return QTextListFormat::ListLowerRoman;
    case NoteListStyle::UpperRoman: return QTextListFormat::ListUpperRoman;
    case NoteListStyle::Checklist:
    case NoteListStyle::Disc:
    default:                        return QTextListFormat::ListDisc;
    }
}

NoteListStyle fromQtBlock(const QTextBlock &block) {
    auto list = block.textList();
    if (!list) return NoteListStyle::None;
    if (block.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker) return NoteListStyle::Checklist;
    switch (list->format().style()) {
    case QTextListFormat::ListDisc:       return NoteListStyle::Disc;
    case QTextListFormat::ListCircle:     return NoteListStyle::Circle;
    case QTextListFormat::ListSquare:     return NoteListStyle::Square;
    case QTextListFormat::ListDecimal:    return NoteListStyle::Decimal;
    case QTextListFormat::ListLowerAlpha: return NoteListStyle::LowerAlpha;
    case QTextListFormat::ListUpperAlpha: return NoteListStyle::UpperAlpha;
    case QTextListFormat::ListLowerRoman: return NoteListStyle::LowerRoman;
    case QTextListFormat::ListUpperRoman: return NoteListStyle::UpperRoman;
    default:                              return NoteListStyle::Disc;
    }
}

QTextListFormat::Style nestedBulletStyle(int indent) {
    if (indent <= 1) return QTextListFormat::ListDisc;
    if (indent == 2) return QTextListFormat::ListCircle;
    return QTextListFormat::ListSquare;
}

QString toRoman(int value, bool upper) {
    static const QPair<int, const char *> table[] = {
        {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"},
        {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"},
        {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}
    };
    int n = qBound(1, value, 3999);
    QString out;
    for (const auto &entry : table) {
        while (n >= entry.first) {
            out += QLatin1String(entry.second);
            n -= entry.first;
        }
    }
    return upper ? out : out.toLower();
}

QString toAlpha(int value, bool upper) {
    int n = qMax(1, value);
    QString out;
    while (n > 0) {
        --n;
        out.prepend(QChar((upper ? u'A' : u'a') + (n % 26)));
        n /= 26;
    }
    return out;
}

QString plainPrefixFor(NoteListStyle style, int index, bool markdownSyntax) {
    switch (style) {
    case NoteListStyle::Disc:       return markdownSyntax ? s("- ") : s("• ");
    case NoteListStyle::Circle:     return markdownSyntax ? s("* ") : s("○ ");
    case NoteListStyle::Square:     return markdownSyntax ? s("+ ") : s("▪ ");
    case NoteListStyle::Decimal:    return QString::number(index) + s(". ");
    case NoteListStyle::LowerAlpha: return toAlpha(index, false) + s(". ");
    case NoteListStyle::UpperAlpha: return toAlpha(index, true) + s(". ");
    case NoteListStyle::LowerRoman: return toRoman(index, false) + s(". ");
    case NoteListStyle::UpperRoman: return toRoman(index, true) + s(". ");
    case NoteListStyle::Checklist:  return s("- [ ] ");
    case NoteListStyle::None:       return {};
    }
    return {};
}

const QRegularExpression &plainListPattern() {
    static const QRegularExpression rx(s("^(\\s*)(?:- \\[[ xX]\\] |[-*+•○▪] |(?:\\d+|[a-zA-Z]|[ivxlcdmIVXLCDM]+)\\. )"));
    return rx;
}
} // namespace

bool NoteEditor::isOrderedListStyle(QTextListFormat::Style style) {
    return style == QTextListFormat::ListDecimal
        || style == QTextListFormat::ListLowerAlpha
        || style == QTextListFormat::ListUpperAlpha
        || style == QTextListFormat::ListLowerRoman
        || style == QTextListFormat::ListUpperRoman;
}

NoteListStyle NoteEditor::currentListStyle() const {
    return fromQtBlock(textCursor().block());
}

void NoteEditor::applyListStyle(NoteListStyle style, bool toggleIfSame) {
    if (auto frame = specialFrame(); frame && frame->frameFormat().stringProperty(SpecialKind) == s("code")) {
        emit problem(s("代码块内仅支持纯代码文本，请先按 Ctrl+Enter 离开代码块再设置列表。"));
        return;
    }
    QScopedValueRollback<bool> guard(pointerEdit, true);
    auto cursor = textCursor();
    QTextFrame *ownerFrame = cursor.currentFrame();
    const int startPos = cursor.selectionStart(), endPos = cursor.selectionEnd();
    QVector<QTextBlock> targets;
    for (auto b = document()->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        if (b.position() == endPos && endPos > startPos) break;
        if (QTextCursor(b).currentFrame() == ownerFrame) targets.append(b);
    }
    if (targets.isEmpty() && cursor.block().isValid()) targets.append(cursor.block());
    if (targets.isEmpty()) return;

    bool allAlreadySame = true;
    for (const auto &b : targets) {
        if (fromQtBlock(b) != style) { allAlreadySame = false; break; }
    }

    cursor.beginEditBlock();
    if (style == NoteListStyle::None || (toggleIfSame && allAlreadySame)) {
        for (const auto &b : targets) {
            if (auto lst = b.textList()) lst->remove(b);
            QTextCursor bc(b);
            auto bf = b.blockFormat();
            bf.setIndent(0);
            bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(124, QTextBlockFormat::ProportionalHeight);
            bc.setBlockFormat(bf);
            if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
        }
        cursor.endEditBlock();
        viewport()->update();
        if (lineNumbers) lineNumbers->update();
        emit objectChanged();
        return;
    }

    const QTextListFormat::Style qtStyle = toQtStyle(style);
    const bool wantChecklist = (style == NoteListStyle::Checklist);
    QMap<int, QTextList *> groupByIndent;

    // Continue an immediately preceding sibling list if it shares the exact target style & indent.
    if (auto prev = targets.first().previous(); prev.isValid() && QTextCursor(prev).currentFrame() == ownerFrame) {
        if (auto prevList = prev.textList()) {
            const bool prevCheck = prev.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker;
            if (prevList->format().style() == qtStyle && prevCheck == wantChecklist) {
                groupByIndent.insert(qBound(1, prevList->format().indent(), 6), prevList);
            }
        }
    }

    for (const auto &b : targets) {
        const int indent = b.textList() ? qBound(1, b.textList()->format().indent(), 6) : 1;
        const auto oldMarker = b.blockFormat().marker();
        if (auto oldList = b.textList()) {
            if (oldList != groupByIndent.value(indent)) oldList->remove(b);
        }
        QTextCursor bc(b);
        auto bf = b.blockFormat();
        bf.setIndent(0);
        bf.setTopMargin(2);
        bf.setBottomMargin(2);
        bf.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
        if (wantChecklist) {
            bf.setMarker(oldMarker == QTextBlockFormat::MarkerType::Checked
                         ? QTextBlockFormat::MarkerType::Checked
                         : QTextBlockFormat::MarkerType::Unchecked);
        } else {
            bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
        }
        bc.setBlockFormat(bf);

        if (auto existing = groupByIndent.value(indent)) {
            if (b.textList() != existing) existing->add(b);
        } else {
            QTextListFormat lf;
            lf.setStyle(qtStyle);
            lf.setIndent(indent);
            groupByIndent.insert(indent, bc.createList(lf));
        }
        if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
    }
    cursor.endEditBlock();
    viewport()->update();
    if (lineNumbers) lineNumbers->update();
    emit objectChanged();
}

void NoteEditor::insertListItems(NoteListStyle style, int count) {
    if (style == NoteListStyle::None || count < 1) return;
    if (auto frame = specialFrame(); frame && frame->frameFormat().stringProperty(SpecialKind) == s("code")) {
        emit problem(s("代码块内仅支持纯代码文本，请先按 Ctrl+Enter 离开代码块再插入列表。"));
        return;
    }
    auto cursor = textCursor();
    if (cursor.hasSelection()) {
        applyListStyle(style, false);
        return;
    }
    QScopedValueRollback<bool> guard(pointerEdit, true);
    cursor.beginEditBlock();
    if (!cursor.block().text().isEmpty() || cursor.block().textList()) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        auto cleanBf = cursor.blockFormat();
        cleanBf.setHeadingLevel(0);
        cleanBf.setIndent(0);
        cleanBf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
        cursor.setBlockFormat(cleanBf);
    }
    const QTextListFormat::Style qtStyle = toQtStyle(style);
    const bool wantChecklist = (style == NoteListStyle::Checklist);
    QTextListFormat lf;
    lf.setStyle(qtStyle);
    lf.setIndent(1);
    QTextList *createdList = cursor.createList(lf);
    int firstItemPos = cursor.block().position();
    for (int i = 0; i < count; ++i) {
        if (i > 0) {
            cursor.insertBlock();
            createdList->add(cursor.block());
        }
        auto bf = cursor.blockFormat();
        bf.setHeadingLevel(0);
        bf.setTopMargin(2);
        bf.setBottomMargin(2);
        bf.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
        bf.setMarker(wantChecklist ? QTextBlockFormat::MarkerType::Unchecked : QTextBlockFormat::MarkerType::NoMarker);
        cursor.setBlockFormat(bf);
    }
    cursor.endEditBlock();
    QTextCursor firstCur(document());
    firstCur.setPosition(firstItemPos);
    setTextCursor(firstCur);
    ensureCursorVisible();
    viewport()->update();
    if (lineNumbers) lineNumbers->update();
    emit objectChanged();
}

void NoteEditor::indentList(int delta) {
    if (delta == 0) return;
    if (auto frame = specialFrame(); frame && frame->frameFormat().stringProperty(SpecialKind) == s("code")) return;
    QScopedValueRollback<bool> guard(pointerEdit, true);
    auto cursor = textCursor();
    QTextFrame *ownerFrame = cursor.currentFrame();
    const int startPos = cursor.selectionStart(), endPos = cursor.selectionEnd();
    QVector<QTextBlock> targets;
    for (auto b = document()->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        if (b.position() == endPos && endPos > startPos) break;
        if (QTextCursor(b).currentFrame() == ownerFrame) targets.append(b);
    }
    if (targets.isEmpty() && cursor.block().isValid()) targets.append(cursor.block());
    if (targets.isEmpty()) return;

    bool anyList = false;
    for (const auto &b : targets) if (b.textList()) { anyList = true; break; }
    if (!anyList) return;

    cursor.beginEditBlock();
    for (const auto &b : targets) {
        auto lst = b.textList();
        if (!lst) continue;
        const int oldIndent = qMax(1, lst->format().indent());
        const int nextIndent = qBound(1, oldIndent + delta, 6);
        if (nextIndent == oldIndent) {
            if (delta < 0 && oldIndent == 1 && targets.size() == 1) {
                lst->remove(b);
                QTextCursor bc(b);
                auto bf = b.blockFormat();
                bf.setIndent(0);
                bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
                bf.setTopMargin(0);
                bf.setBottomMargin(0);
                bf.setLineHeight(124, QTextBlockFormat::ProportionalHeight);
                bc.setBlockFormat(bf);
                if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
            }
            continue;
        }
        const bool isCheck = b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker;
        QTextListFormat::Style targetStyle = lst->format().style();
        if (!isCheck && !isOrderedListStyle(targetStyle)) {
            targetStyle = nestedBulletStyle(nextIndent);
        }
        lst->remove(b);
        QTextList *joinList = nullptr;
        for (auto prev = b.previous(); prev.isValid() && QTextCursor(prev).currentFrame() == ownerFrame; prev = prev.previous()) {
            auto pl = prev.textList();
            if (!pl) break;
            const int pi = pl->format().indent();
            if (pi < nextIndent) break;
            if (pi == nextIndent && pl->format().style() == targetStyle
                && (prev.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker) == isCheck) {
                joinList = pl;
                break;
            }
        }
        if (joinList) {
            joinList->add(b);
        } else {
            QTextCursor bc(b);
            QTextListFormat lf;
            lf.setStyle(targetStyle);
            lf.setIndent(nextIndent);
            bc.createList(lf);
        }
    }
    cursor.endEditBlock();
    viewport()->update();
    if (lineNumbers) lineNumbers->update();
    emit objectChanged();
}

void NoteEditor::toggleChecklistAtCursor() {
    QScopedValueRollback<bool> guard(pointerEdit, true);
    auto cursor = textCursor();
    const int startPos = cursor.selectionStart(), endPos = cursor.selectionEnd();
    QVector<QTextBlock> targets;
    for (auto b = document()->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        if (b.position() == endPos && endPos > startPos) break;
        if (b.textList() && b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker) targets.append(b);
    }
    if (targets.isEmpty()) {
        applyListStyle(NoteListStyle::Checklist, false);
        return;
    }
    cursor.beginEditBlock();
    for (const auto &b : targets) {
        QTextCursor bc(b);
        auto bf = b.blockFormat();
        const bool checked = bf.marker() == QTextBlockFormat::MarkerType::Checked;
        bf.setMarker(checked ? QTextBlockFormat::MarkerType::Unchecked : QTextBlockFormat::MarkerType::Checked);
        bc.setBlockFormat(bf);
        if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
    }
    cursor.endEditBlock();
    viewport()->update();
    emit objectChanged();
}

bool NoteEditor::isOverCheckbox(const QPoint &pos) const {
    auto block = cursorForPosition(pos).block();
    if (!block.isValid() || !block.textList() || block.blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker) return false;
    const auto layout = document()->documentLayout();
    const QRectF br = layout->blockBoundingRect(block).translated(documentOffset());
    const bool hasLine = block.layout() && block.layout()->lineCount() > 0;
    const qreal textLeft = hasLine ? (br.left() + block.layout()->lineAt(0).x()) : qreal(cursorRect(QTextCursor(block)).left());
    const qreal lineH = hasLine ? block.layout()->lineAt(0).height() : QFontMetricsF(document()->defaultFont()).height();
    const qreal lineTop = br.top() + (hasLine ? block.layout()->lineAt(0).y() : 0.0);
    return QRectF(textLeft - 26.0, lineTop - 2.0, 24.0, lineH + 4.0).contains(pos);
}

bool NoteEditor::toggleCheckboxAtPoint(const QPoint &pos) {
    if (!isOverCheckbox(pos)) return false;
    auto block = cursorForPosition(pos).block();
    if (!block.isValid()) return false;
    QScopedValueRollback<bool> guard(pointerEdit, true);
    QTextCursor bc(block);
    bc.beginEditBlock();
    auto bf = block.blockFormat();
    const bool checked = bf.marker() == QTextBlockFormat::MarkerType::Checked;
    bf.setMarker(checked ? QTextBlockFormat::MarkerType::Unchecked : QTextBlockFormat::MarkerType::Checked);
    bc.setBlockFormat(bf);
    bc.endEditBlock();
    if (blockHighlighter) blockHighlighter->rehighlightBlock(block);
    viewport()->update();
    emit objectChanged();
    return true;
}

void NoteEditor::paintCrispChecklists(QPainter &painter) {
    auto layout = document()->documentLayout();
    const QPointF offset = documentOffset();
    const QRectF viewRect = viewport()->rect();
    const bool dark = Theme::isDark();
    const QColor baseBg = viewport()->palette().color(QPalette::Base);

    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        auto list = block.textList();
        if (!block.isVisible() || !list) continue;
        const auto marker = block.blockFormat().marker();
        const auto listStyle = list->format().style();
        const bool isBullet = (marker == QTextBlockFormat::MarkerType::NoMarker)
            && (listStyle == QTextListFormat::ListDisc || listStyle == QTextListFormat::ListCircle || listStyle == QTextListFormat::ListSquare);
        const bool showEmptyHint = hasFocus() && block == textCursor().block() && block.text().isEmpty();
        if (marker == QTextBlockFormat::MarkerType::NoMarker && !isBullet && !showEmptyHint) continue;

        const QRectF br = layout->blockBoundingRect(block).translated(offset);
        if (br.bottom() < viewRect.top() - 10 || br.top() > viewRect.bottom() + 10) continue;

        const bool hasLine = block.layout() && block.layout()->lineCount() > 0;
        const qreal textLeft = hasLine ? (br.left() + block.layout()->lineAt(0).x()) : qreal(cursorRect(QTextCursor(block)).left());
        const qreal lineH = hasLine ? block.layout()->lineAt(0).height() : QFontMetricsF(document()->defaultFont()).height();
        const qreal lineTop = br.top() + (hasLine ? block.layout()->lineAt(0).y() : 0.0);

        // Determine underlying card background if inside an alert block.
        QColor eraseBg = baseBg;
        for (auto f = QTextCursor(block).currentFrame(); f && f != document()->rootFrame(); f = f->parentFrame()) {
            if (f->frameFormat().hasProperty(SpecialKind)) {
                const QString kind = f->frameFormat().stringProperty(SpecialKind);
                if (!dark) eraseBg = NoteEditor::paperBlockTint(kind);
                else {
                    if (kind == s("REMARK")) eraseBg = QColor(s("#161920"));
                    else if (kind == s("NOTE")) eraseBg = QColor(s("#121a24"));
                    else if (kind == s("TIP")) eraseBg = QColor(s("#111d18"));
                    else if (kind == s("IMPORTANT")) eraseBg = QColor(s("#191524"));
                    else if (kind == s("CAUTION")) eraseBg = QColor(s("#211417"));
                    else eraseBg = QColor(s("#201a12"));
                }
                break;
            }
        }

        painter.save();
        if (isBullet || marker != QTextBlockFormat::MarkerType::NoMarker) {
            painter.fillRect(QRectF(textLeft - 25.0, lineTop, 24.5, lineH), eraseBg);
        }
        painter.setRenderHint(QPainter::Antialiasing, true);

        if (isBullet) {
            const QColor bulletCol = dark ? QColor(s("#dde3ec")) : QColor(s("#1f2b25"));
            const QPointF center(textLeft - 13.5, lineTop + lineH * 0.52);
            if (listStyle == QTextListFormat::ListDisc) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(bulletCol);
                painter.drawEllipse(center, 3.15, 3.15);
            } else if (listStyle == QTextListFormat::ListCircle) {
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(bulletCol, 1.45));
                painter.drawEllipse(center, 2.95, 2.95);
            } else {
                painter.setPen(Qt::NoPen);
                painter.setBrush(bulletCol);
                painter.drawRoundedRect(QRectF(center.x() - 3.0, center.y() - 3.0, 6.0, 6.0), 1.2, 1.2);
            }
        } else if (marker != QTextBlockFormat::MarkerType::NoMarker) {
            const qreal boxSize = 14.5;
            const QRectF box(std::round(textLeft - 21.0) + 0.25, std::round(lineTop + (lineH - boxSize) * 0.5) + 0.25, boxSize, boxSize);
            if (marker == QTextBlockFormat::MarkerType::Checked) {
                const QColor checkFill = dark ? QColor(s("#328760")) : QColor(s("#2c684b"));
                painter.setPen(Qt::NoPen);
                painter.setBrush(checkFill);
                painter.drawRoundedRect(box, 3.6, 3.6);
                painter.setPen(QPen(QColor(s("#f6fbf8")), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                QPainterPath tick;
                tick.moveTo(box.left() + 3.4, box.top() + 7.5);
                tick.lineTo(box.left() + 6.2, box.top() + 10.4);
                tick.lineTo(box.left() + 11.3, box.top() + 4.4);
                painter.drawPath(tick);
            } else {
                const QColor uncheckedFill = dark ? QColor(s("#141820")) : QColor(Qt::white);
                const QColor uncheckedBorder = dark ? QColor(s("#5a6577")) : QColor(s("#8b9c93"));
                painter.setBrush(uncheckedFill);
                painter.setPen(QPen(uncheckedBorder, 1.4));
                painter.drawRoundedRect(box, 3.6, 3.6);
            }
        }
        if (showEmptyHint) {
            painter.setRenderHint(QPainter::TextAntialiasing, true);
            painter.setFont(document()->defaultFont());
            painter.setPen(dark ? QColor(s("#566070")) : QColor(s("#94a39b")));
            painter.drawText(QRectF(textLeft + 2.0, lineTop, qMax(80.0, viewRect.width() - textLeft - 24.0), lineH),
                             Qt::AlignLeft | Qt::AlignVCenter, s("输入列表内容，Enter 新增下一项…"));
        }
        painter.restore();
    }
}

bool NoteEditor::handleListKeyPress(QKeyEvent *event) {
    if (auto frame = specialFrame(); frame && frame->frameFormat().stringProperty(SpecialKind) == s("code")) return false;
    auto cursor = textCursor();
    auto block = cursor.block();
    if (!block.isValid()) return false;

    // 1. Tab / Shift+Tab inside lists (outside tables) adjusts nesting level cleanly.
    if (block.textList() && !cursor.currentTable() && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
        && !event->modifiers().testFlag(Qt::ControlModifier) && !event->modifiers().testFlag(Qt::AltModifier)) {
        const bool outdent = (event->key() == Qt::Key_Backtab) || event->modifiers().testFlag(Qt::ShiftModifier);
        indentList(outdent ? -1 : 1);
        return true;
    }

    // 2. Enter on a list item: exit/outdent if empty; reset checklist marker to Unchecked on new item.
    if (block.textList() && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && event->modifiers() == Qt::NoModifier && !cursor.hasSelection()) {
        if (block.text().trimmed().isEmpty()) {
            if (block.textList()->format().indent() > 1) indentList(-1);
            else applyListStyle(NoteListStyle::None, false);
            return true;
        }
        const bool wasChecklist = block.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker;
        cursor.beginEditBlock();
        QTextEdit::keyPressEvent(event);
        auto nextBlock = textCursor().block();
        if (nextBlock.isValid() && nextBlock != block) {
            QTextCursor nc(nextBlock);
            auto bf = nextBlock.blockFormat();
            bf.setTopMargin(2);
            bf.setBottomMargin(2);
            bf.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
            if (wasChecklist) bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
            nc.setBlockFormat(bf);
            if (blockHighlighter) {
                blockHighlighter->rehighlightBlock(block);
                blockHighlighter->rehighlightBlock(nextBlock);
            }
        }
        cursor.endEditBlock();
        viewport()->update();
        emit objectChanged();
        return true;
    }

    // 3. Backspace at position 0 of a list item removes the bullet/number instead of merging prematurely.
    if (block.textList() && event->key() == Qt::Key_Backspace && event->modifiers() == Qt::NoModifier
        && !cursor.hasSelection() && cursor.positionInBlock() == 0) {
        if (block.textList()->format().indent() > 1) indentList(-1);
        else applyListStyle(NoteListStyle::None, false);
        return true;
    }

    // 4. Auto-list trigger on Space at start of a plain paragraph (two undo steps so Ctrl+Z restores literal text).
    if (!block.textList() && event->key() == Qt::Key_Space && !cursor.hasSelection()
        && (event->modifiers() == Qt::NoModifier || event->modifiers() == Qt::ShiftModifier)) {
        const int posInBlock = cursor.positionInBlock();
        if (posInBlock >= 1 && posInBlock <= 3) {
            const QString prefix = block.text().left(posInBlock);
            NoteListStyle matched = NoteListStyle::None;
            bool preChecked = false;
            if (prefix == s("-") || prefix == s("*")) matched = NoteListStyle::Disc;
            else if (prefix == s("+")) matched = NoteListStyle::Circle;
            else if (prefix == s("[]") || prefix == s("[ ]")) matched = NoteListStyle::Checklist;
            else if (prefix == s("[x]") || prefix == s("[X]")) { matched = NoteListStyle::Checklist; preChecked = true; }
            else if (prefix == s("1.")) matched = NoteListStyle::Decimal;
            else if (prefix == s("a.")) matched = NoteListStyle::LowerAlpha;
            else if (prefix == s("A.")) matched = NoteListStyle::UpperAlpha;
            else if (prefix == s("i.")) matched = NoteListStyle::LowerRoman;
            else if (prefix == s("I.")) matched = NoteListStyle::UpperRoman;

            if (matched != NoteListStyle::None) {
                QTextEdit::keyPressEvent(event); // Step 1: literal space insertion
                QScopedValueRollback<bool> guard(pointerEdit, true);
                QTextCursor transformCursor(block);
                transformCursor.beginEditBlock(); // Step 2: auto-convert to rich list
                transformCursor.setPosition(block.position());
                transformCursor.setPosition(block.position() + posInBlock + 1, QTextCursor::KeepAnchor);
                transformCursor.removeSelectedText();
                setTextCursor(transformCursor);
                applyListStyle(matched, false);
                if (preChecked) {
                    QTextCursor checkCur(block);
                    auto bf = block.blockFormat();
                    bf.setMarker(QTextBlockFormat::MarkerType::Checked);
                    checkCur.setBlockFormat(bf);
                    if (blockHighlighter) blockHighlighter->rehighlightBlock(block);
                }
                transformCursor.endEditBlock();
                viewport()->update();
                emit objectChanged();
                return true;
            }
        }
    }
    return false;
}

QJsonArray NoteEditor::serializeListLayouts() const {
    QJsonArray items;
    QHash<QTextList *, int> groups;
    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        if (auto lst = block.textList()) {
            if (!groups.contains(lst)) groups.insert(lst, groups.size());
            items.append(QJsonObject{
                {s("g"), groups.value(lst)},
                {s("s"), int(lst->format().style())},
                {s("i"), qBound(1, lst->format().indent(), 6)},
                {s("m"), int(block.blockFormat().marker())}
            });
        }
    }
    return items;
}

void NoteEditor::restoreListLayouts(const QJsonArray &savedLists) {
    QVector<QTextBlock> listBlocks;
    for (auto block = document()->begin(); block.isValid(); block = block.next()) {
        if (block.textList()) listBlocks.append(block);
    }
    if (listBlocks.isEmpty()) return;

    // Even without sidecar metadata, give imported Markdown lists crisp spacing and highlight checked items.
    if (savedLists.isEmpty() || savedLists.size() != listBlocks.size()) {
        for (const auto &b : listBlocks) {
            QTextCursor bc(b);
            auto bf = b.blockFormat();
            bf.setTopMargin(2);
            bf.setBottomMargin(2);
            bf.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
            bc.setBlockFormat(bf);
            if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
        }
        return;
    }

    QHash<int, QTextList *> restoredGroups;
    for (int idx = 0; idx < listBlocks.size(); ++idx) {
        const auto b = listBlocks[idx];
        const auto meta = savedLists[idx].toObject();
        const int groupId = meta.value(s("g")).toInt(idx);
        const auto style = static_cast<QTextListFormat::Style>(meta.value(s("s")).toInt(int(QTextListFormat::ListDisc)));
        const int indent = qBound(1, meta.value(s("i")).toInt(1), 6);
        const auto marker = static_cast<QTextBlockFormat::MarkerType>(meta.value(s("m")).toInt(0));

        if (auto old = b.textList()) old->remove(b);
        QTextCursor bc(b);
        auto bf = b.blockFormat();
        bf.setIndent(0);
        bf.setTopMargin(2);
        bf.setBottomMargin(2);
        bf.setLineHeight(130, QTextBlockFormat::ProportionalHeight);
        bf.setMarker(marker);
        bc.setBlockFormat(bf);

        if (auto targetList = restoredGroups.value(groupId, nullptr)) {
            targetList->add(b);
        } else {
            QTextListFormat lf;
            lf.setStyle(style);
            lf.setIndent(indent);
            restoredGroups.insert(groupId, bc.createList(lf));
        }
        if (blockHighlighter) blockHighlighter->rehighlightBlock(b);
    }
}

void TextEditor::applyListStyle(NoteListStyle style, bool markdownSyntax) {
    auto cursor = textCursor();
    const int startPos = cursor.selectionStart(), endPos = cursor.selectionEnd();
    QVector<QTextBlock> blocks;
    for (auto b = document()->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        if (b.position() == endPos && endPos > startPos) break;
        blocks.append(b);
    }
    if (blocks.isEmpty() && cursor.block().isValid()) blocks.append(cursor.block());
    if (blocks.isEmpty()) return;

    const auto &rx = plainListPattern();
    bool allMatchTarget = (style != NoteListStyle::None);
    for (int i = 0; i < blocks.size() && allMatchTarget; ++i) {
        const QString line = blocks[i].text();
        const QString expected = plainPrefixFor(style, i + 1, markdownSyntax);
        const auto m = rx.match(line);
        if (!m.hasMatch()) { allMatchTarget = false; break; }
        const QString markerSlice = line.mid(m.capturedLength(1), m.capturedLength(0) - m.capturedLength(1));
        if (style == NoteListStyle::Checklist) {
            if (!markerSlice.startsWith(s("- ["))) allMatchTarget = false;
        } else if (markerSlice != expected) {
            allMatchTarget = false;
        }
    }

    const bool stripOnly = (style == NoteListStyle::None || allMatchTarget);
    cursor.beginEditBlock();
    int seq = 1;
    for (const auto &b : blocks) {
        const QString line = b.text();
        const auto m = rx.match(line);
        const QString indent = m.hasMatch() ? m.captured(1) : QString();
        const int replaceLen = m.hasMatch() ? m.capturedLength(0) : 0;
        QTextCursor bc(b);
        bc.setPosition(b.position());
        bc.setPosition(b.position() + replaceLen, QTextCursor::KeepAnchor);
        bc.insertText(stripOnly ? indent : (indent + plainPrefixFor(style, seq++, markdownSyntax)));
    }
    cursor.endEditBlock();
    ensureCursorVisible();
}

void TextEditor::insertListItems(NoteListStyle style, int count, bool markdownSyntax) {
    if (style == NoteListStyle::None || count < 1) return;
    auto cursor = textCursor();
    if (cursor.hasSelection()) {
        applyListStyle(style, markdownSyntax);
        return;
    }
    cursor.beginEditBlock();
    if (!cursor.block().text().isEmpty()) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertText(s("\n"));
    }
    const QString firstPrefix = plainPrefixFor(style, 1, markdownSyntax);
    const int firstTargetPos = cursor.position() + firstPrefix.size();
    QStringList lines;
    for (int i = 1; i <= count; ++i) lines.append(plainPrefixFor(style, i, markdownSyntax));
    cursor.insertText(lines.join(u'\n'));
    cursor.endEditBlock();
    QTextCursor firstCur(document());
    firstCur.setPosition(qMin(firstTargetPos, document()->characterCount() - 1));
    setTextCursor(firstCur);
    ensureCursorVisible();
}

void TextEditor::indentSelection(int delta) {
    if (delta == 0) return;
    auto cursor = textCursor();
    const int startPos = cursor.selectionStart(), endPos = cursor.selectionEnd();
    QVector<QTextBlock> blocks;
    for (auto b = document()->findBlock(startPos); b.isValid() && b.position() <= endPos; b = b.next()) {
        if (b.position() == endPos && endPos > startPos) break;
        blocks.append(b);
    }
    if (blocks.isEmpty() && cursor.block().isValid()) blocks.append(cursor.block());
    cursor.beginEditBlock();
    for (const auto &b : blocks) {
        QTextCursor bc(b);
        bc.setPosition(b.position());
        if (delta > 0) {
            bc.insertText(s("    "));
        } else {
            const QString line = b.text();
            int removeCount = 0;
            while (removeCount < 4 && removeCount < line.size() && line[removeCount] == u' ') ++removeCount;
            if (removeCount == 0 && !line.isEmpty() && line[0] == u'\t') removeCount = 1;
            if (removeCount > 0) {
                bc.setPosition(b.position() + removeCount, QTextCursor::KeepAnchor);
                bc.removeSelectedText();
            }
        }
    }
    cursor.endEditBlock();
}

void TextEditor::keyPressEvent(QKeyEvent *event) {
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && event->modifiers() == Qt::NoModifier && !textCursor().hasSelection()) {
        auto cursor = textCursor();
        const auto block = cursor.block();
        const QString line = block.text();
        static const QRegularExpression numRx(s("^(\\s*)(\\d+)\\. (.*)$"));
        static const QRegularExpression alphaRx(s("^(\\s*)([a-zA-Z])\\. (.*)$"));
        static const QRegularExpression checkRx(s("^(\\s*)- \\[[ xX]\\] (.*)$"));
        static const QRegularExpression bulletRx(s("^(\\s*)([-*+•○▪]) (.*)$"));

        auto continueOrExit = [&](const QString &indent, const QString &nextPrefix, const QString &body) -> bool {
            if (cursor.positionInBlock() < line.size() && !body.isEmpty()) return false;
            cursor.beginEditBlock();
            if (body.trimmed().isEmpty()) {
                cursor.setPosition(block.position());
                cursor.setPosition(block.position() + line.size(), QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
            } else {
                cursor.insertText(u'\n' + indent + nextPrefix);
            }
            cursor.endEditBlock();
            setTextCursor(cursor);
            ensureCursorVisible();
            return true;
        };

        if (const auto m = numRx.match(line); m.hasMatch()) {
            if (continueOrExit(m.captured(1), QString::number(m.captured(2).toInt() + 1) + s(". "), m.captured(3))) return;
        } else if (const auto m2 = checkRx.match(line); m2.hasMatch()) {
            if (continueOrExit(m2.captured(1), s("- [ ] "), m2.captured(2))) return;
        } else if (const auto m3 = bulletRx.match(line); m3.hasMatch()) {
            if (continueOrExit(m3.captured(1), m3.captured(2) + u' ', m3.captured(3))) return;
        } else if (const auto m4 = alphaRx.match(line); m4.hasMatch()) {
            const QChar ch = m4.captured(2)[0];
            const QChar nextCh = (ch == u'z' || ch == u'Z') ? ch : QChar(ch.unicode() + 1);
            if (continueOrExit(m4.captured(1), QString(nextCh) + s(". "), m4.captured(3))) return;
        }
    }
    QPlainTextEdit::keyPressEvent(event);
}
