#include <QtWidgets>
#include <QtNetwork>
#include <memory>
#include <deque>
#include <algorithm>
#include "engine_dialog.h"
class Window : public QWidget {
    struct Job { QUrl url; QString path; int row; };
    struct Active { Job job; QSaveFile file; QNetworkReply* reply=nullptr; bool failed=false; QCryptographicHash hash{QCryptographicHash::Sha256};
        explicit Active(Job j):job(std::move(j)),file(job.path){} };
    QNetworkAccessManager net;
    QTableWidget* table=new QTableWidget(0,4);
    QPlainTextEdit* input=new QPlainTextEdit;
    QLineEdit* folder=new QLineEdit(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    QSpinBox* limit=new QSpinBox;
    std::deque<Job> queue;
    QHash<int,QNetworkReply*> running;
    QSet<QString> reserved;
    QSet<QByteArray> seen;
    void status(int row,const QString& s){table->item(row,3)->setText(s);}
    void pump(){
        while(!queue.empty() && running.size()<limit->value()){
            auto j=queue.front(); queue.pop_front();
            auto a=std::make_shared<Active>(j);
            a->file.setDirectWriteFallback(false);
            if(QFileInfo::exists(j.path)||!a->file.open(QIODevice::WriteOnly)){
                status(j.row,QStringLiteral("目标已存在或无法写入"));continue;
            }
            QNetworkRequest req(j.url);
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
            req.setTransferTimeout(30000);
            auto ssl=QSslConfiguration::defaultConfiguration();
            ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
            ssl.setProtocol(QSsl::TlsV1_2OrLater);
            req.setSslConfiguration(ssl);
            a->reply=net.get(req); auto* r=a->reply; running.insert(j.row,r);
            status(j.row,QStringLiteral("下载中"));
            connect(r,&QNetworkReply::sslErrors,this,[r](const QList<QSslError>&){r->abort();});
            connect(r,&QIODevice::readyRead,this,[a,r]{
                auto bytes=r->readAll();
                if(!a->failed){if(a->file.write(bytes)!=bytes.size()){a->failed=true;r->abort();}else a->hash.addData(bytes);}
            });
            connect(r,&QNetworkReply::downloadProgress,this,[this,j](qint64 n,qint64 total){
                table->item(j.row,2)->setText(total>0?QString::number(100.0*n/total,'f',1)+"%":QString::number(n)+" B");
            });
            connect(r,&QNetworkReply::finished,this,[this,a,r,j]{
                auto rest=r->readAll();
                if(!a->failed && !rest.isEmpty()){if(a->file.write(rest)!=rest.size())a->failed=true;else a->hash.addData(rest);}
                int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                bool ok=!a->failed && r->error()==QNetworkReply::NoError && code>=200 && code<300 && code!=206 && !QFileInfo::exists(j.path);
                if(ok)ok=a->file.commit();else a->file.cancelWriting();
                status(j.row,ok?QStringLiteral("已完成"):QStringLiteral("失败或已取消"));
                if(ok)table->item(j.row,3)->setToolTip(QStringLiteral("SHA-256: ")+QString::fromLatin1(a->hash.result().toHex()));
                running.remove(j.row); r->deleteLater(); pump();
            });
        }
    }
public:
    Window(){
        setWindowTitle(QStringLiteral("OpenDownload 全能下载器 0.1"));resize(900,600);
        auto* layout=new QVBoxLayout(this);
        input->setPlaceholderText(QStringLiteral("每行一个 HTTP/HTTPS 链接"));input->setMaximumHeight(110);
        layout->addWidget(input);
        auto* bar=new QHBoxLayout;
        auto* browse=new QPushButton(QStringLiteral("选择目录"));auto* add=new QPushButton(QStringLiteral("添加任务"));auto* cancel=new QPushButton(QStringLiteral("取消所选"));
        limit->setRange(1,16);limit->setValue(3);
        bar->addWidget(folder);bar->addWidget(browse);bar->addWidget(new QLabel(QStringLiteral("并发")));bar->addWidget(limit);bar->addWidget(add);bar->addWidget(cancel);layout->addLayout(bar);
        table->setHorizontalHeaderLabels({QStringLiteral("文件"),QStringLiteral("来源"),QStringLiteral("进度"),QStringLiteral("状态")});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionBehavior(QAbstractItemView::SelectRows);layout->addWidget(table);
        auto* advanced=new QPushButton(QStringLiteral("aria2 持久化下载"));layout->addWidget(advanced);connect(advanced,&QPushButton::clicked,this,[this]{EngineDialog dialog(this);dialog.exec();});
        connect(browse,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getExistingDirectory(this,QStringLiteral("保存目录"),folder->text());if(!p.isEmpty())folder->setText(p);});
        connect(limit,&QSpinBox::valueChanged,this,[this](int){pump();});
        connect(add,&QPushButton::clicked,this,[this]{
            QDir dir(QFileInfo(folder->text()).canonicalFilePath()); if(!dir.exists()||folder->text().trimmed().isEmpty()){QMessageBox::warning(this,"OpenDownload",QStringLiteral("请选择有效目录"));return;}
            for(auto line:input->toPlainText().split('\n')){
                QUrl u(line.trimmed(),QUrl::StrictMode);u.setFragment(QString());
                if(!u.isValid()||u.host().isEmpty()||!u.userInfo().isEmpty()||(u.scheme()!="http"&&u.scheme()!="https"))continue;
                auto key=u.toEncoded();if(seen.contains(key))continue;
                QString name=QFileInfo(u.path()).fileName();name.replace(QRegularExpression(QStringLiteral("[^a-zA-Z0-9._-]")),"_");
                if(name.isEmpty()||name=="."||name=="..")name="download";
                name=name.left(100);
                QString path;do{path=dir.absoluteFilePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+"_"+name);}while(reserved.contains(path)||QFileInfo::exists(path));
                reserved.insert(path);seen.insert(key);int row=table->rowCount();table->insertRow(row);
                table->setItem(row,0,new QTableWidgetItem(QFileInfo(path).fileName()));table->setItem(row,1,new QTableWidgetItem(u.host()));table->setItem(row,2,new QTableWidgetItem("0%"));table->setItem(row,3,new QTableWidgetItem(QStringLiteral("等待")));
                queue.push_back({u,path,row});
            }input->clear();pump();
        });
        connect(cancel,&QPushButton::clicked,this,[this]{
            auto rows=table->selectionModel()->selectedRows();
            for(const auto& idx:rows){int row=idx.row();std::erase_if(queue,[row](const Job& j){return j.row==row;});if(!running.contains(row)&&table->item(row,3)->text()==QStringLiteral("等待"))status(row,QStringLiteral("已取消"));}
            for(const auto& idx:rows){if(running.contains(idx.row()))running.value(idx.row())->abort();}
        });
    }
    ~Window() override {for(auto* r:running){QObject::disconnect(r,nullptr,this,nullptr);r->abort();}}
};
int main(int argc,char** argv){QApplication app(argc,argv);if(app.arguments().contains("--queue-self-test")){
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName("OpenDownloadQueueTest-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        EngineDialog d;
        auto* input=d.findChild<QPlainTextEdit*>("queueInput");
        auto* add=d.findChild<QPushButton*>("queueAdd");
        auto* table=d.findChild<QTableWidget*>("queueTable");
        if(!input||!add||!table)return 2;
        QStringList urls;for(int i=0;i<10000;++i)urls<<"https://example.invalid/"+QString::number(i);
        input->setPlainText(urls.join('\n'));add->click();
        if(table->rowCount()!=10000)return 3;
        input->setPlainText(urls.join('\n'));add->click();
        if(table->rowCount()!=10000)return 4;
    }
    {EngineDialog d;auto* t=d.findChild<QTableWidget*>("queueTable");if(!t||t->rowCount()!=10000)return 5;}
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();
    return 0;
}Window window;window.show();return app.exec();}
