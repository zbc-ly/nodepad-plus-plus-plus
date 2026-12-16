#pragma once
#include <QtWidgets>

struct FlowSource { QString title,source; int start=-1,length=0; };
QVector<FlowSource> flowSources(const QString &text);
QString flowNodeText(const QString &source,const QString &id);
QString renameFlowNode(const QString &source,const QString &id,const QString &text,QString *error=nullptr);
QString appendFlowNode(const QString &source,const QString &parent,const QString &text,QString *error=nullptr);
QString connectFlowNodes(const QString &source,const QString &from,const QString &to,QString *error=nullptr);

class FlowWebView : public QWidget {
    Q_OBJECT
public:
    explicit FlowWebView(const QString &workspace,QWidget *parent=nullptr);
    ~FlowWebView() override;
    void renderSource(const QString &source);
    void requestSvg();
    void capture(const QString &path);
    void command(const QString &name,const QString &id = {});
    void setDarkTheme(bool dark);
signals:
    void rendered(const QJsonObject &result);
    void svgReady(const QString &svg);
    void failed(const QString &message);
    void captured(bool success);
    void nodeSelected(const QString &id);
    void nodeEditRequested(const QString &id);
    void actionRequested(const QJsonObject &action);
    void uiChanged(const QJsonObject &state);
protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    void initialize();
    void sendSource();
    void receive(const QString &json);
};

class FlowPreview : public QWidget {
    Q_OBJECT
public:
    explicit FlowPreview(const QString &workspace,QWidget *parent=nullptr);
    void setSources(const QVector<FlowSource> &sources,const QString &name,int active=-1);
    void selectDiagram(int index);
    int selectedDiagram() const { return selector->currentIndex(); }
    FlowWebView *webView() const { return web; }
    void refreshTheme();
    void setAiStatus(const QString &message, bool busy = false);
signals:
    void sourceEdited(int index,const QString &expected,const QString &replacement,const QString &noteName);
    void historyRequested(bool redo);
    void aiFixRequested(int index,const QString &source,const QString &error,const QString &noteName);
    void aiGenerateRequested();
private:
    QString root;
    QVector<FlowSource> sources;
    QComboBox *selector=nullptr;
    QLabel *status=nullptr;
    QPushButton *aiGenerateButton=nullptr;
    QPushButton *aiFixButton=nullptr;
    FlowWebView *web=nullptr;
    QStringList nodeIds;
    QString lastError;
    void applyAction(const QJsonObject &action);
    void renderCurrent();
};
