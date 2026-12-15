#include "flowpreview.h"
#include "storage.h"
#include "theme.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <WebView2.h>
#include <atomic>

namespace {
QString s(const char *value){return QString::fromUtf8(value);}
template<class Interface,class... Args> class Handler final : public Interface {
    std::atomic<ULONG> references{1};IID iid;std::function<HRESULT(Args...)> callback;
public:
    Handler(REFIID id,std::function<HRESULT(Args...)> function):iid(id),callback(std::move(function)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **value) override {if(!value)return E_POINTER;*value=nullptr;if(IsEqualIID(id,IID_IUnknown)||IsEqualIID(id,iid)){*value=static_cast<Interface*>(this);AddRef();return S_OK;}return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++references;}
    ULONG STDMETHODCALLTYPE Release() override{const auto left=--references;if(!left)delete this;return left;}
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override{return callback(args...);}
};
QString errorText(HRESULT error){return s("预览组件错误 0x%1").arg(quint32(error),8,16,QChar(u'0'));}
}
struct FlowWebView::Impl {
    QString root,page,pending,lastSent;bool started=false,ready=false,closing=false;int revision=0,initAttempt=0,crashRetries=0;
    HRESULT com=E_FAIL;QLibrary loader;
    ICoreWebView2Environment *environment=nullptr;ICoreWebView2Controller *controller=nullptr;ICoreWebView2 *web=nullptr;
    EventRegistrationToken messages{},navigation{},processFailed{};
    void releaseWebView(){
        ready=false;
        if(web){web->remove_WebMessageReceived(messages);web->remove_NavigationStarting(navigation);web->remove_ProcessFailed(processFailed);web->Release();web=nullptr;}
        if(controller){controller->Close();controller->Release();controller=nullptr;}
        if(environment){environment->Release();environment=nullptr;}
        messages={};navigation={};processFailed={};
    }
};
FlowWebView::FlowWebView(const QString &workspace,QWidget *parent):QWidget(parent),impl(std::make_unique<Impl>()){
    impl->root=workspace;setAttribute(Qt::WA_NativeWindow);setMinimumSize(260,180);
}
FlowWebView::~FlowWebView(){
    impl->closing=true;
    impl->releaseWebView();
    if(SUCCEEDED(impl->com))CoUninitialize();
}
void FlowWebView::showEvent(QShowEvent *event){QWidget::showEvent(event);initialize();}
void FlowWebView::resizeEvent(QResizeEvent *event){QWidget::resizeEvent(event);if(impl->controller){RECT rectangle;GetClientRect(reinterpret_cast<HWND>(winId()),&rectangle);impl->controller->put_Bounds(rectangle);impl->controller->NotifyParentWindowPositionChanged();}}
void FlowWebView::initialize(){
    if(impl->started||impl->closing)return;
    impl->started=true;
    const int attempt=++impl->initAttempt;
    impl->page=QFileInfo(QDir(QCoreApplication::applicationDirPath()).filePath(s("mermaid/index.html"))).canonicalFilePath();
    if(impl->page.isEmpty()){emit failed(s("流程图资源缺失，请使用完整便携版文件夹。"));return;}
    const auto cache=QDir(impl->root).filePath(s(".nodepad/preview-runtime"));
    if(!Storage::withinWorkspace(impl->root,cache)||!QDir().mkpath(cache)){emit failed(s("无法在当前工作区创建预览缓存。"));return;}
    if(!SUCCEEDED(impl->com)){
        impl->com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(FAILED(impl->com)){emit failed(errorText(impl->com));return;}
    }
    if(!impl->loader.isLoaded()){impl->loader.setFileName(QDir(QCoreApplication::applicationDirPath()).filePath(s("WebView2Loader.dll")));impl->loader.setLoadHints(QLibrary::PreventUnloadHint);}
    using Create=HRESULT(STDMETHODCALLTYPE *)(PCWSTR,PCWSTR,ICoreWebView2EnvironmentOptions*,ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    auto create=reinterpret_cast<Create>(impl->loader.resolve("CreateCoreWebView2EnvironmentWithOptions"));if(!create){emit failed(s("缺少 WebView2Loader.dll，请保留完整运行目录。"));return;}
    const QPointer<FlowWebView> weak=this;
    auto handler=new Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,HRESULT,ICoreWebView2Environment*>(IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,[weak,attempt](HRESULT result,ICoreWebView2Environment *environment){
        if(!weak||weak->impl->closing||weak->impl->initAttempt!=attempt)return S_OK;
        if(FAILED(result)||!environment){emit weak->failed(s("流程图预览需要 Microsoft Edge WebView2 Runtime。")+errorText(result));return S_OK;}
        environment->AddRef();weak->impl->environment=environment;
        auto controllerHandler=new Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>(IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,[weak,attempt](HRESULT created,ICoreWebView2Controller *controller){
            if(!weak||weak->impl->closing||weak->impl->initAttempt!=attempt)return S_OK;
            if(FAILED(created)||!controller){emit weak->failed(errorText(created));return S_OK;}
            controller->AddRef();weak->impl->controller=controller;controller->get_CoreWebView2(&weak->impl->web);auto web=weak->impl->web;
            ICoreWebView2Settings *settings=nullptr;web->get_Settings(&settings);if(settings){settings->put_AreDefaultContextMenusEnabled(FALSE);settings->put_AreDevToolsEnabled(FALSE);settings->put_IsStatusBarEnabled(FALSE);settings->Release();}
            auto messages=new Handler<ICoreWebView2WebMessageReceivedEventHandler,ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs*>(IID_ICoreWebView2WebMessageReceivedEventHandler,[weak](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs *args){
                if(!weak||weak->impl->closing)return S_OK;
                LPWSTR value=nullptr;if(SUCCEEDED(args->get_WebMessageAsJson(&value))){const auto json=QString::fromWCharArray(value);CoTaskMemFree(value);weak->receive(json);}return S_OK;
            });web->add_WebMessageReceived(messages,&weak->impl->messages);messages->Release();
            auto navigation=new Handler<ICoreWebView2NavigationStartingEventHandler,ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs*>(IID_ICoreWebView2NavigationStartingEventHandler,[weak](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs *args){
                if(!weak||weak->impl->closing)return S_OK;
                LPWSTR value=nullptr;args->get_Uri(&value);const auto url=QUrl(QString::fromWCharArray(value));CoTaskMemFree(value);if(QFileInfo(url.toLocalFile()).canonicalFilePath()!=weak->impl->page)args->put_Cancel(TRUE);return S_OK;
            });web->add_NavigationStarting(navigation,&weak->impl->navigation);navigation->Release();
            auto crashed=new Handler<ICoreWebView2ProcessFailedEventHandler,ICoreWebView2*,ICoreWebView2ProcessFailedEventArgs*>(IID_ICoreWebView2ProcessFailedEventHandler,[weak](ICoreWebView2*,ICoreWebView2ProcessFailedEventArgs*){
                if(!weak||weak->impl->closing)return S_OK;
                QTimer::singleShot(0,weak.data(),[weak]{
                    if(!weak||weak->impl->closing)return;
                    weak->impl->releaseWebView();weak->impl->started=false;
                    if(weak->impl->crashRetries<2&&weak->isVisible()){
                        ++weak->impl->crashRetries;emit weak->failed(s("流程图预览组件异常退出，正在自动恢复…"));
                        QTimer::singleShot(300,weak.data(),[weak]{if(weak&&!weak->impl->closing&&weak->isVisible())weak->initialize();});
                    }else emit weak->failed(s("流程图预览进程异常退出，重新打开预览面板可重试。"));
                });
                return S_OK;
            });web->add_ProcessFailed(crashed,&weak->impl->processFailed);crashed->Release();
            RECT rectangle;GetClientRect(reinterpret_cast<HWND>(weak->winId()),&rectangle);controller->put_Bounds(rectangle);controller->put_IsVisible(TRUE);
            const auto url=QUrl::fromLocalFile(weak->impl->page).toString(QUrl::FullyEncoded).toStdWString();const auto navigated=web->Navigate(url.c_str());if(FAILED(navigated))emit weak->failed(errorText(navigated));
            return S_OK;
        });const auto started=environment->CreateCoreWebView2Controller(reinterpret_cast<HWND>(weak->winId()),controllerHandler);controllerHandler->Release();if(FAILED(started))emit weak->failed(errorText(started));return S_OK;
    });const auto folder=QDir::toNativeSeparators(cache).toStdWString();const auto result=create(nullptr,folder.c_str(),nullptr,handler);handler->Release();if(FAILED(result))emit failed(s("无法启动 WebView2 预览。")+errorText(result));
    QTimer::singleShot(15000,this,[weak,attempt]{if(weak&&!weak->impl->closing&&weak->impl->initAttempt==attempt&&!weak->impl->ready)emit weak->failed(s("流程图预览未能加载，请检查 WebView2 Runtime 和程序的 mermaid 资源目录。"));});
}
void FlowWebView::renderSource(const QString &source){impl->pending=source;if(impl->ready)sendSource();else if(isVisible())initialize();}
void FlowWebView::sendSource(){
    if(!impl->ready||!impl->web)return;
    const QJsonObject message{{s("type"),s("render")},{s("source"),impl->pending},{s("revision"),++impl->revision},{s("theme"),Theme::isDark()?s("dark"):s("light")}};
    const auto json=QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)).toStdWString();impl->web->PostWebMessageAsJson(json.c_str());impl->lastSent=impl->pending;
}
void FlowWebView::receive(const QString &json){
    const auto message=QJsonDocument::fromJson(json.toUtf8()).object();const auto type=message.value(s("type")).toString();
    if(type==s("ready")){impl->ready=true;impl->crashRetries=0;sendSource();}
    else if(type==s("result")&&message.value(s("revision")).toInt()==impl->revision)emit rendered(message);
    else if(type==s("flowAction")&&message.value(s("revision")).toInt()==impl->revision)emit actionRequested(message);
    else if(type==s("uiState")&&message.value(s("revision")).toInt()==impl->revision)emit uiChanged(message);
    else if(type==s("selectNode")&&message.value(s("revision")).toInt()==impl->revision)emit nodeSelected(message.value(s("id")).toString());
    else if(type==s("editNode")&&message.value(s("revision")).toInt()==impl->revision){
        // Modal Qt editing must begin after WebView2's COM event callback returns.
        const auto id=message.value(s("id")).toString();const int revision=impl->revision;
        QTimer::singleShot(0,this,[this,id,revision]{if(revision==impl->revision)emit nodeEditRequested(id);});
    }
    else if(type==s("svg"))emit svgReady(message.value(s("svg")).toString());
}
void FlowWebView::command(const QString &name,const QString &id){if(!impl->ready)return;const auto json=QString::fromUtf8(QJsonDocument(QJsonObject{{s("type"),name},{s("id"),id}}).toJson(QJsonDocument::Compact)).toStdWString();impl->web->PostWebMessageAsJson(json.c_str());}
void FlowWebView::setDarkTheme(bool dark){command(s("setTheme"),dark?s("dark"):s("light"));}
void FlowWebView::requestSvg(){command(s("export"));}
void FlowWebView::capture(const QString &path){
    if(!impl->ready||!Storage::writablePath(path)){emit captured(false);return;}IStream *stream=nullptr;if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))){emit captured(false);return;}
    const QPointer<FlowWebView> weak=this;
    auto handler=new Handler<ICoreWebView2CapturePreviewCompletedHandler,HRESULT>(IID_ICoreWebView2CapturePreviewCompletedHandler,[weak,stream,path](HRESULT result){
        bool success=false;if(weak&&SUCCEEDED(result)){STATSTG stat{};stream->Stat(&stat,STATFLAG_NONAME);if(stat.cbSize.QuadPart<32*1024*1024){LARGE_INTEGER zero{};stream->Seek(zero,STREAM_SEEK_SET,nullptr);QByteArray bytes(stat.cbSize.LowPart,Qt::Uninitialized);ULONG size=0;if(SUCCEEDED(stream->Read(bytes.data(),bytes.size(),&size))&&size==ULONG(bytes.size())){auto expected=Storage::snapshot(path);QString error;success=Storage::save(path,bytes,expected,&error);}}}stream->Release();if(weak)emit weak->captured(success);return S_OK;
    });const auto result=impl->web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG,stream,handler);handler->Release();if(FAILED(result)){stream->Release();emit captured(false);}
}
