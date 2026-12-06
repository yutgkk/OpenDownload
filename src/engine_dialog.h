#pragma once
#include <QtWidgets>
#include <QtCore>
class EngineDialog : public QDialog {
    QJsonArray jobs;
    QString root, database, engine, scanner;
    QTableWidget *table=new QTableWidget(0,3);
    QPlainTextEdit *input=new QPlainTextEdit;
    QSpinBox *connections=new QSpinBox;
    QProcess *process=nullptr;
    int active=-1;
    bool paused=false;
    bool storageOk=true;
    QLockFile *lock=nullptr;
    bool save(){
        QSaveFile f(database); f.setDirectWriteFallback(false);
        auto bytes=QJsonDocument(jobs).toJson(QJsonDocument::Compact);
        if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit()){
            storageOk=false; paused=true; QMessageBox::warning(this,"OpenDownload",QStringLiteral("任务保存失败，已停止调度"));return false;
        }return true;
    }
    void showRows(){
        table->setRowCount(jobs.size());
        for(int i=0;i<jobs.size();++i){
            auto j=jobs.at(i).toObject();
            table->setItem(i,0,new QTableWidgetItem(j.value("id").toString()));
            table->setItem(i,1,new QTableWidgetItem(j.value("source").toString()));
            table->setItem(i,2,new QTableWidgetItem(j.value("state").toString()));
        }
    }
    bool state(int i,const QString& v){
        auto j=jobs.at(i).toObject();j["state"]=v;jobs.replace(i,j);
        if(table->item(i,2))table->item(i,2)->setText(v);
        return save();
    }
    QString jobDir(const QJsonObject& j) const {
        return QDir(root).filePath(j.value("id").toString());
    }
    void finish(const QString& value){
        const int i=active;active=-1; if(i>=0)state(i,value);
        if(!paused&&storageOk)QTimer::singleShot(0,this,[this]{pump();});
    }
    void scan(const QString& path){
        if(scanner.isEmpty()){finish(QStringLiteral("下载完成 / 未扫描"));return;}
        auto *p=new QProcess(this);process=p;
        p->setProgram(scanner);p->setArguments({"--recursive","--no-summary","--",path});
        p->setStandardOutputFile(QProcess::nullDevice());p->setStandardErrorFile(QProcess::nullDevice());
        connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e){if(e==QProcess::FailedToStart&&process==p){process=nullptr;p->deleteLater();finish(QStringLiteral("扫描器启动失败 / 未验证"));}});
        connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,p](int code,QProcess::ExitStatus es){
            if(process!=p)return;process=nullptr;p->deleteLater();
            finish(paused?QStringLiteral("扫描中断 / 未验证"):es!=QProcess::NormalExit?QStringLiteral("扫描异常 / 未验证"):code==0?QStringLiteral("下载完成 / 扫描未发现威胁"):code==1?QStringLiteral("发现威胁 / 请勿打开"):QStringLiteral("扫描失败 / 未验证"));
        });p->start();
    }
    void pump(){
        if(paused||!storageOk||active>=0||engine.isEmpty())return;
        for(int i=0;i<jobs.size();++i){
            auto j=jobs.at(i).toObject();if(j.value("state").toString()!=QStringLiteral("等待"))continue;
            auto dir=jobDir(j);
            if(!QDir().mkpath(dir)||QFileInfo(dir).isSymLink()||QFileInfo(dir).canonicalFilePath()!=QDir::cleanPath(dir)){
                if(!state(i,QStringLiteral("目录异常")))return;continue;
            }
            active=i;if(!state(i,QStringLiteral("下载中"))){active=-1;return;}
            auto *p=new QProcess(this);process=p;
            QStringList args={"--no-conf","--check-certificate=true","--min-tls-version=TLSv1.2","--continue=true","--allow-overwrite=false","--auto-file-renaming=false","--check-integrity=true","--seed-time=0","--enable-rpc=false","--max-tries=3","--timeout=30","--max-connection-per-server="+QString::number(connections->value()),"--split="+QString::number(connections->value()),"--dir="+dir};
            const QString hash=j.value("sha256").toString();
            if(!hash.isEmpty())args<<"--checksum=sha-256="+hash;
            args<<"--"<<j.value("source").toString();
            p->setProgram(engine);p->setArguments(args);
            p->setStandardOutputFile(QProcess::nullDevice());p->setStandardErrorFile(QProcess::nullDevice());
            connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e){if(e==QProcess::FailedToStart&&process==p){process=nullptr;p->deleteLater();finish(QStringLiteral("引擎启动失败"));}});
            connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,p,dir](int code,QProcess::ExitStatus es){
                if(process!=p)return;process=nullptr;p->deleteLater();
                if(paused){finish(QStringLiteral("等待"));return;}
                if(es!=QProcess::NormalExit||code!=0){finish(QStringLiteral("下载或校验失败"));return;}
                if(!state(active,QStringLiteral("待扫描"))){active=-1;return;}scan(dir);
            });p->start();return;
        }
    }
public:
    explicit EngineDialog(QWidget* parent=nullptr):QDialog(parent){
        setWindowTitle(QStringLiteral("aria2 持久化下载"));resize(900,550);
        auto base=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        QDir().mkpath(base);root=QDir(base).filePath("payloads");QDir().mkpath(root);
        root=QFileInfo(root).canonicalFilePath();database=QDir(base).filePath("jobs.json");
        lock=new QLockFile(database+".lock");lock->setStaleLockTime(0);
        storageOk=!root.isEmpty()&&lock->tryLock(0);
        QFile f(database);
        if(storageOk&&f.exists()){
            if(!f.open(QIODevice::ReadOnly))storageOk=false;
            else {QJsonParseError err;auto doc=QJsonDocument::fromJson(f.readAll(),&err);
                if(err.error!=QJsonParseError::NoError||!doc.isArray())storageOk=false;
                else {jobs=doc.array();for(int i=0;i<jobs.size();++i){
                    auto j=jobs.at(i).toObject();
                    if(!QRegularExpression("^[a-f0-9-]{36}$").match(j.value("id").toString()).hasMatch()){storageOk=false;break;}
                    if(j.value("state").toString()==QStringLiteral("下载中"))j["state"]=QStringLiteral("等待");
                    if(j.value("state").toString()==QStringLiteral("待扫描"))j["state"]=QStringLiteral("扫描中断 / 未验证");
                    jobs.replace(i,j);
                }}
            }
        }
        auto *layout=new QVBoxLayout(this);
        layout->addWidget(new QLabel(QStringLiteral("每行一个 HTTP/HTTPS 或 magnet 链接；HTTP 链接可在空格后附可信 SHA-256。文件保存在应用数据目录。")));
        layout->addWidget(new QLabel(root));layout->addWidget(input);
        auto *bar=new QHBoxLayout;layout->addLayout(bar);
        auto button=[&](const QString& label){auto *b=new QPushButton(label);bar->addWidget(b);return b;};
        auto *selectEngine=button(QStringLiteral("选择 aria2c"));auto *selectScanner=button(QStringLiteral("选择 clamscan"));
        auto *add=button(QStringLiteral("加入队列"));auto *start=button(QStringLiteral("开始/恢复"));auto *stop=button(QStringLiteral("停止调度"));
        connections->setRange(1,16);connections->setValue(4);bar->addWidget(connections);
        table->setHorizontalHeaderLabels({QStringLiteral("任务ID"),QStringLiteral("来源"),QStringLiteral("状态")});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);table->setEditTriggers(QAbstractItemView::NoEditTriggers);layout->addWidget(table);
        showRows();
        connect(selectEngine,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,QStringLiteral("选择可信 aria2c 可执行文件"));if(!p.isEmpty())engine=p;});
        connect(selectScanner,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,QStringLiteral("选择可信 ClamAV clamscan"));if(!p.isEmpty())scanner=p;});
        connect(add,&QPushButton::clicked,this,[this]{
            if(!storageOk)return;
            for(auto line:input->toPlainText().split('\n')){
                auto parts=line.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(parts.isEmpty()||parts.size()>2)continue;
                QUrl u(parts[0],QUrl::StrictMode);auto scheme=u.scheme();
                if(!u.isValid()||!u.userInfo().isEmpty()||((scheme!="http"&&scheme!="https")&&scheme!="magnet"))continue;
                if(scheme!="magnet"&&u.host().isEmpty())continue;
                QString hash=parts.size()==2?parts[1].toLower():QString();
                if(!hash.isEmpty()&&(scheme=="magnet"||!QRegularExpression("^[0-9a-f]{64}$").match(hash).hasMatch()))continue;
                bool duplicate=false;for(const auto& v:jobs)if(v.toObject().value("source").toString()==parts[0]){duplicate=true;break;}
                if(duplicate)continue;
                jobs.append(QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"source",parts[0]},{"sha256",hash},{"state",QStringLiteral("等待")}});
            }
            if(save()){showRows();input->clear();}
        });
        connect(start,&QPushButton::clicked,this,[this]{paused=false;pump();});
        connect(stop,&QPushButton::clicked,this,[this]{paused=true;if(process)process->terminate();});
        if(!storageOk){add->setEnabled(false);start->setEnabled(false);QTimer::singleShot(0,this,[this]{QMessageBox::warning(this,"OpenDownload",QStringLiteral("队列被占用或损坏，禁止覆盖"));});}
    }
    ~EngineDialog() override {
        paused=true;if(process){disconnect(process,nullptr,this,nullptr);process->terminate();if(!process->waitForFinished(3000)){process->kill();process->waitForFinished(3000);}}
        delete lock;
    }
};
