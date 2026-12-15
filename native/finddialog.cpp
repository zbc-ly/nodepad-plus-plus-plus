#include "finddialog.h"
#include "window.h"
#include "theme.h"
#include <algorithm>
namespace {
QString extended(const QString &text) {
    QString result;
    for(int i=0;i<text.size();++i) {
        if(text[i]==u'\\'&&i+1<text.size()) {
            const auto ch=text[++i];
            if(ch==u'n')result+=u'\n';else if(ch==u'r')result+=u'\r';else if(ch==u't')result+=u'\t';
            else if(ch==u'\\')result+=u'\\';else {result+=u'\\';result+=ch;}
        } else result+=text[i];
    }
    return result;
}
QString expanded(const QString &text,const QRegularExpressionMatch &match) {
    QString result;
    for(int i=0;i<text.size();++i) {
        if((text[i]==u'\\'||text[i]==u'$')&&i+1<text.size()&&text[i+1].isDigit()) {
            int end=i+1;while(end<text.size()&&text[end].isDigit())++end;
            result+=match.captured(text.mid(i+1,end-i-1).toInt());i=end-1;
        } else if(text[i]==u'\\'&&i+1<text.size())result+=extended(text.mid(i++,2));
        else result+=text[i];
    }
    return result;
}
}
FindDialog::FindDialog(MainWindow *owner):QDialog(owner),window(owner) {
    setObjectName(QStringLiteral("findReplaceDialog"));
    setWindowFlags(Qt::Widget);
    setAttribute(Qt::WA_StyledBackground,true);
    setModal(false);
    if(window)window->installEventFilter(this);

    auto layout=new QVBoxLayout(this);
    layout->setContentsMargins(12,10,12,10);
    layout->setSpacing(8);

    // Row 1: Expand toggle + Find input + Prev / Next / Count / Close
    auto findRow=new QHBoxLayout;findRow->setSpacing(5);
    toggleReplaceBtn=new QToolButton;
    toggleReplaceBtn->setToolTip(QStringLiteral("展开/收起替换栏 (Ctrl+H)"));
    toggleReplaceBtn->setFixedSize(26,28);
    toggleReplaceBtn->setCheckable(true);
    connect(toggleReplaceBtn,&QToolButton::toggled,this,&FindDialog::setReplaceVisible);
    findRow->addWidget(toggleReplaceBtn);

    query=new QComboBox;query->setEditable(true);query->setObjectName(QStringLiteral("findText"));
    query->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    query->lineEdit()->setPlaceholderText(QStringLiteral("查找内容…"));
    query->lineEdit()->setClearButtonEnabled(true);
    findRow->addWidget(query,1);

    auto iconBtn=[&](const QString &iconName,const QString &tip,const QString &objName,auto cb){
        auto b=new QPushButton;b->setIcon(Theme::icon(iconName));b->setIconSize(QSize(15,15));
        b->setToolTip(tip);b->setObjectName(objName);b->setFixedSize(30,28);
        b->setStyleSheet(QStringLiteral("QPushButton{padding:0;}"));
        connect(b,&QPushButton::clicked,this,cb);findRow->addWidget(b);return b;
    };
    iconBtn(QStringLiteral("chevron-up"),QStringLiteral("查找上一个 (Shift+F3)"),QStringLiteral("findPrevious"),[this]{next(true);});
    auto nextButton=iconBtn(QStringLiteral("chevron-down"),QStringLiteral("查找下一个 (F3)"),QStringLiteral("findNext"),[this]{next();});
    nextButton->setDefault(true);
    nextButton->setStyleSheet(QString());

    auto countBtn=new QPushButton(QStringLiteral("计数"));countBtn->setObjectName(QStringLiteral("countMatches"));
    countBtn->setToolTip(QStringLiteral("统计当前匹配总数"));countBtn->setStyleSheet(QStringLiteral("QPushButton{padding:4px 9px;font-size:11px;}"));
    connect(countBtn,&QPushButton::clicked,this,[this]{
        const auto list=matches();updateHighlights(list);
        if(!query->currentText().isEmpty()&&!status->property("error").toBool())
            status->setText(QStringLiteral("当前%1：%2 处匹配").arg(selectionOnly->isChecked()?QStringLiteral("选区"):QStringLiteral("文件")).arg(list.size()));
    });
    findRow->addWidget(countBtn);
    iconBtn(QStringLiteral("关闭"),QStringLiteral("关闭查找卡片 (Esc)"),QStringLiteral("closeFind"),[this]{hide();});
    layout->addLayout(findRow);

    // Row 2: Replace input + Replace / Replace All (collapsible)
    replaceRow=new QWidget;
    auto repLayout=new QHBoxLayout(replaceRow);repLayout->setContentsMargins(31,0,0,0);repLayout->setSpacing(5);
    replacement=new QComboBox;replacement->setEditable(true);replacement->setObjectName(QStringLiteral("replaceText"));
    replacement->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    replacement->lineEdit()->setPlaceholderText(QStringLiteral("替换为…"));
    repLayout->addWidget(replacement,1);
    replaceButton=new QPushButton(QStringLiteral("替换"));replaceButton->setObjectName(QStringLiteral("replaceOne"));
    replaceButton->setStyleSheet(QStringLiteral("QPushButton{padding:4px 10px;font-size:11px;}"));
    connect(replaceButton,&QPushButton::clicked,this,[this]{replace(false);});
    repLayout->addWidget(replaceButton);
    replaceAllButton=new QPushButton(QStringLiteral("全部替换"));replaceAllButton->setObjectName(QStringLiteral("replaceAll"));
    replaceAllButton->setStyleSheet(QStringLiteral("QPushButton{padding:4px 10px;font-size:11px;}"));
    connect(replaceAllButton,&QPushButton::clicked,this,[this]{replace(true);});
    repLayout->addWidget(replaceAllButton);
    layout->addWidget(replaceRow);

    // Row 3: Pill toggles + Search mode selector
    auto optionsRow=new QHBoxLayout;optionsRow->setContentsMargins(31,0,0,0);optionsRow->setSpacing(5);
    caseSensitive=new QCheckBox(QStringLiteral("Aa 大小写"));caseSensitive->setObjectName(QStringLiteral("matchCase"));
    wholeWord=new QCheckBox(QStringLiteral("全词"));wholeWord->setObjectName(QStringLiteral("wholeWord"));
    wrap=new QCheckBox(QStringLiteral("循环"));wrap->setChecked(true);wrap->setObjectName(QStringLiteral("wrapSearch"));
    selectionOnly=new QCheckBox(QStringLiteral("选区"));selectionOnly->setObjectName(QStringLiteral("selectionOnly"));
    for(auto box:{caseSensitive,wholeWord,wrap,selectionOnly}){
        box->setProperty("pill",true);
        optionsRow->addWidget(box);
        connect(box,&QCheckBox::toggled,this,[this]{if(isVisible()&&!query->currentText().isEmpty())updateHighlights(matches(false));});
    }
    optionsRow->addStretch(1);
    mode=new QComboBox;mode->setObjectName(QStringLiteral("searchMode"));
    mode->addItems({QStringLiteral("普通文本"),QStringLiteral("扩展 \\n \\t"),QStringLiteral("正则 .*")});
    mode->setStyleSheet(QStringLiteral("QComboBox{font-size:11px;padding:2px 6px;min-height:20px;}"));
    connect(mode,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{if(isVisible()&&!query->currentText().isEmpty())updateHighlights(matches(false));});
    optionsRow->addWidget(mode);
    layout->addLayout(optionsRow);

    // Row 4: Subtle status strip
    status=new QLabel(QStringLiteral("支持普通、扩展转义与正则匹配 · Esc 关闭"));
    status->setObjectName(QStringLiteral("findStatus"));status->setWordWrap(true);
    layout->addWidget(status);

    connect(query->lineEdit(),&QLineEdit::returnPressed,this,[this]{next();});
    connect(query->lineEdit(),&QLineEdit::textChanged,this,[this](const QString &t){
        if(!isVisible())return;
        if(t.isEmpty()){clearHighlights();status->setText(QStringLiteral("输入关键字实时高亮匹配项"));}
        else {const auto list=matches(false);updateHighlights(list);if(!status->property("error").toBool())status->setText(QStringLiteral("找到 %1 处匹配").arg(list.size()));}
    });

    setReplaceVisible(false);
    new QShortcut(QKeySequence::FindNext,this,[this]{next();});
    new QShortcut(QKeySequence::FindPrevious,this,[this]{next(true);});
    new QShortcut(QKeySequence::Find,this,[this]{setReplaceVisible(false);query->setFocus();});
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+H")),this,[this]{setReplaceVisible(true);replacement->setFocus();});
}
void FindDialog::setReplaceVisible(bool visible) {
    {QSignalBlocker b(toggleReplaceBtn);toggleReplaceBtn->setChecked(visible);}
    toggleReplaceBtn->setIcon(Theme::icon(visible?QStringLiteral("chevron-down"):QStringLiteral("chevron-up")));
    toggleReplaceBtn->setText(visible?QStringLiteral("▾"):QStringLiteral("▸"));
    toggleReplaceBtn->setIcon(QIcon());
    replaceRow->setVisible(visible);
    if(isVisible())reposition();
}
void FindDialog::reposition() {
    if(!window)return;
    const int cardW=qMin(480,qMax(340,window->width()-40));
    setFixedWidth(cardW);
    adjustSize();
    int topY=52;
    if(auto tw=window->tabWidget())topY=tw->mapTo(window,QPoint(0,tw->tabBar()->height()+10)).y();
    const int x=qMax(12,window->width()-width()-24);
    move(x,qMax(8,topY));
    raise();
}
bool FindDialog::eventFilter(QObject *watched,QEvent *event) {
    if(watched==window&&event->type()==QEvent::Resize&&isVisible())reposition();
    return QDialog::eventFilter(watched,event);
}
void FindDialog::hideEvent(QHideEvent *event) {
    clearHighlights();
    QDialog::hideEvent(event);
}
void FindDialog::clearHighlights() {
    if(!window)return;
    if(auto note=window->current()){
        if(note->rich)note->rich->setExtraSelections({});
        else if(note->plain)note->plain->setExtraSelections({});
    }
}
void FindDialog::refreshTheme() {
    if(isVisible()&&!query->currentText().isEmpty())updateHighlights(matches(false));
    update();
}
void FindDialog::updateHighlights(const QVector<Match> &list) {
    if(!window||!isVisible())return;
    auto note=window->current();if(!note)return;
    if(list.isEmpty()||list.size()>500){clearHighlights();return;}
    QList<QTextEdit::ExtraSelection> extras;
    extras.reserve(list.size());
    QTextCharFormat fmt;
    fmt.setBackground(Theme::isDark()?QColor(218,162,48,88):QColor(253,230,138,145));
    auto doc=note->document();
    for(const auto &m:list){
        if(m.length<=0)continue;
        QTextEdit::ExtraSelection sel;
        sel.cursor=QTextCursor(doc);
        sel.cursor.setPosition(m.start);
        sel.cursor.setPosition(m.start+m.length,QTextCursor::KeepAnchor);
        sel.format=fmt;
        extras.append(sel);
    }
    if(note->rich)note->rich->setExtraSelections(extras);
    else if(note->plain)note->plain->setExtraSelections(extras);
}
void FindDialog::remember(QComboBox *box) {
    const auto text=box->currentText();if(text.isEmpty())return;
    const int old=box->findText(text);if(old>=0)box->removeItem(old);box->insertItem(0,text);box->setCurrentIndex(0);while(box->count()>20)box->removeItem(20);
}
void FindDialog::openPage(bool replacePage) {
    if(auto note=window->current()) {
        const auto cursor=note->rich?note->rich->textCursor():note->plain->textCursor();scope=cursor;
        selectionOnly->setChecked(false);selectionOnly->setEnabled(cursor.hasSelection());
        if(cursor.hasSelection()&&!cursor.selectedText().contains(QChar::ParagraphSeparator))query->setEditText(cursor.selectedText());
    }
    setReplaceVisible(replacePage);
    reposition();show();raise();query->setFocus();query->lineEdit()->selectAll();
    if(!query->currentText().isEmpty())updateHighlights(matches(false));
}
QVector<FindDialog::Match> FindDialog::matches(bool recordHistory) {
    QVector<Match> result;
    auto setErr=[this](bool err){if(status->property("error").toBool()!=err){status->setProperty("error",err);status->style()->unpolish(status);status->style()->polish(status);}};
    setErr(false);
    auto fail=[this,setErr](const QString &message){status->setText(message);setErr(true);};
    auto note=window->current();if(!note){fail(QStringLiteral("请先打开文件。"));return result;}
    QString pattern=query->currentText();if(pattern.isEmpty()){fail(QStringLiteral("请输入查找内容。"));return result;}
    if(recordHistory){remember(query);remember(replacement);}
    if(mode->currentIndex()!=2)pattern=QRegularExpression::escape(mode->currentIndex()==1?extended(pattern):pattern);
    if(wholeWord->isChecked())pattern=QStringLiteral("(?<![\\p{L}\\p{N}_])(?:")+pattern+QStringLiteral(")(?![\\p{L}\\p{N}_])");
    auto options=QRegularExpression::UseUnicodePropertiesOption|QRegularExpression::MultilineOption;
    if(!caseSensitive->isChecked())options|=QRegularExpression::CaseInsensitiveOption;
    QRegularExpression expression(pattern,options);if(!expression.isValid()){fail(QStringLiteral("正则表达式错误：")+expression.errorString());return result;}
    auto document=note->document();
    int begin=0,end=document->characterCount()-1;
    if(selectionOnly->isChecked()) {
        if(scope.isNull()||scope.document()!=document||!scope.hasSelection()){fail(QStringLiteral("选区已失效，请重新选中内容并打开查找窗口。"));return result;}
        begin=scope.selectionStart();end=scope.selectionEnd();
    }
    const auto repText=replacement->currentText();
    if(cachedDocument==document&&cachedRevision==document->revision()&&cachedPattern==pattern&&cachedReplacement==repText&&cachedMode==mode->currentIndex()&&cachedFlags==int(options)&&cachedBegin==begin&&cachedEnd==end)return cachedMatches;
    QString text=document->toRawText();text.replace(QChar::ParagraphSeparator,u'\n');text.replace(QChar::LineSeparator,u'\n');
    end=qMin(end,int(text.size()));
    auto iterator=expression.globalMatch(text,begin);
    while(iterator.hasNext()) {
        const auto match=iterator.next();if(match.capturedStart()>end)break;if(match.capturedEnd()>end)continue;
        // A text replacement must never remove image objects or table frame markers.
        const auto selected=match.captured();if(selected.contains(QChar(0xfffc))||selected.contains(QChar(0xfdd0))||selected.contains(QChar(0xfdd1)))continue;
        result.append({int(match.capturedStart()),int(match.capturedLength()),mode->currentIndex()==2?expanded(repText,match):mode->currentIndex()==1?extended(repText):repText});
    }
    cachedDocument=document;cachedRevision=document->revision();cachedPattern=pattern;cachedReplacement=repText;
    cachedMode=mode->currentIndex();cachedFlags=int(options);cachedBegin=begin;cachedEnd=end;cachedMatches=result;
    return result;
}
void FindDialog::showMatch(const Match &match) {
    auto note=window->current();if(!note)return;QTextCursor cursor(note->document());cursor.setPosition(match.start);cursor.setPosition(match.start+match.length,QTextCursor::KeepAnchor);
    if(note->rich){note->rich->clearObjects();note->rich->setTextCursor(cursor);note->rich->ensureCursorVisible();}else{note->plain->setTextCursor(cursor);note->plain->ensureCursorVisible();}
}
void FindDialog::next(bool backwards) {
    const auto list=matches();if(status->property("error").toBool())return;
    if(list.isEmpty()){status->setText(QStringLiteral("未找到匹配内容。"));return;}
    auto note=window->current();const auto cursor=note->rich?note->rich->textCursor():note->plain->textCursor();
    int index=-1;
    if(backwards){
        auto it=std::upper_bound(list.cbegin(),list.cend(),cursor.selectionStart(),[](int pos,const Match &m){return pos<m.start;});
        for(int i=int(it-list.cbegin())-1;i>=0;--i)if(list[i].start+list[i].length<=cursor.selectionStart()&&(list[i].length>0||list[i].start<cursor.position())){index=i;break;}
    } else {
        auto it=std::lower_bound(list.cbegin(),list.cend(),cursor.selectionEnd(),[](const Match &m,int pos){return m.start<pos;});
        for(int i=int(it-list.cbegin());i<list.size();++i)if(list[i].start>=cursor.selectionEnd()&&(list[i].length>0||list[i].start>cursor.position())){index=i;break;}
    }
    const bool cycled=index<0;if(cycled&&wrap->isChecked())index=backwards?list.size()-1:0;
    if(index<0){status->setText(QStringLiteral("已到达查找范围的%1。").arg(backwards?QStringLiteral("开头"):QStringLiteral("末尾")));return;}
    showMatch(list[index]);status->setText(QStringLiteral("第 %1 / %2 处匹配%3").arg(index+1).arg(list.size()).arg(cycled?QStringLiteral("（已循环）"):QString()));
}
void FindDialog::replace(bool all) {
    const auto list=matches();if(status->property("error").toBool())return;
    auto note=window->current();auto cursor=note->rich?note->rich->textCursor():note->plain->textCursor();
    if(!all) {
        for(const auto &match:list)if(match.start==cursor.selectionStart()&&match.length==cursor.selectionEnd()-cursor.selectionStart()) {
            cursor.beginEditBlock();cursor.insertText(match.replacement);cursor.endEditBlock();
            if(note->rich)note->rich->setTextCursor(cursor);else note->plain->setTextCursor(cursor);next();return;
        }
        next();return;
    }
    if(note->rich)note->rich->clearObjects();
    cursor.beginEditBlock();for(auto it=list.crbegin();it!=list.crend();++it){cursor.setPosition(it->start);cursor.setPosition(it->start+it->length,QTextCursor::KeepAnchor);cursor.insertText(it->replacement);}cursor.endEditBlock();
    status->setText(QStringLiteral("已替换 %1 处（可按 Ctrl+Z 一次撤销）。").arg(list.size()));
}
