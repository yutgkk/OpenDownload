#pragma once
#include <QtWidgets>
#include <QtCore>
class EngineDialog : public QDialog {
    QJsonArray jobs;
    QString root, database, engine, scanner, ffmpeg;
    QTableWidget *table=new QTableWidget(0,3);
    QPlainTextEdit *input=new QPlainTextEdit;
    QSpinBox *connections=new QSpinBox;
    QProcess *process=nullptr;
    int active=-1;
    bool paused=true;
    bool stopping=false;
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
        if(paused||!storageOk||active>=0)return;
        for(int i=0;i<jobs.size();++i){
            auto j=jobs.at(i).toObject();if(j.value("state").toString()!=QStringLiteral("等待"))continue;
            const QString kind=j.value("kind").toString();
            const bool hls=kind=="hls";
            const QString program=hls?ffmpeg:engine;
            if(program.isEmpty())continue;
            auto dir=jobDir(j);
            if(!QDir().mkpath(dir)||QFileInfo(dir).isSymLink()||QFileInfo(dir).canonicalFilePath()!=QDir::cleanPath(dir)){
                if(!state(i,QStringLiteral("目录异常")))return;continue;
            }
            active=i;stopping=false;if(!state(i,QStringLiteral("下载中"))){active=-1;return;}
            auto *p=new QProcess(this);process=p;
            QStringList args={"--no-conf","--check-certificate=true","--min-tls-version=TLSv1.2","--continue=true","--allow-overwrite=false","--auto-file-renaming=false","--check-integrity=true","--seed-time=0","--enable-rpc=false","--max-tries=3","--timeout=30","--max-connection-per-server="+QString::number(connections->value()),"--split="+QString::number(connections->value()),"--dir="+dir};
            const QString hash=j.value("sha256").toString();
            if(!hash.isEmpty())args<<"--checksum=sha-256="+hash;
            if(kind=="torrent"){
                const QString torrent=QDir(dir).filePath("input.torrent");
                if(!QFileInfo(torrent).isFile()||QFileInfo(torrent).isSymLink()){
                    process=nullptr;p->deleteLater();finish(QStringLiteral("种子文件不存在或异常"));return;
                }
                args<<"--torrent-file="+torrent;
            }else args<<"--"<<j.value("source").toString();
            if(hls){
                const QString output=QDir(dir).filePath("video.mp4");
                if(QFileInfo::exists(output)||QFileInfo::exists(QDir(dir).filePath("partial.mp4"))){
                    process=nullptr;p->deleteLater();finish(QStringLiteral("M3U8 输出已存在，拒绝覆盖"));return;
                }
                args=QStringList{"-nostdin","-hide_banner","-loglevel","error","-n","-tls_verify","1","-protocol_whitelist","http,https,tcp,tls,crypto","-rw_timeout","30000000","-i",j.value("source").toString(),"-map","0:v:0?","-map","0:a:0?","-c","copy","-f","mp4",QDir(dir).filePath("partial.mp4")};
            }
            p->setProgram(program);p->setArguments(args);
            p->setStandardOutputFile(QProcess::nullDevice());p->setStandardErrorFile(QProcess::nullDevice());
            connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e){if(e==QProcess::FailedToStart&&process==p){process=nullptr;p->deleteLater();finish(QStringLiteral("引擎启动失败"));}});
            connect(p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,p,dir,hls](int code,QProcess::ExitStatus es){
                if(process!=p)return;process=nullptr;p->deleteLater();
                if(stopping){finish(hls?QStringLiteral("M3U8 已中断，需重新添加任务"):QStringLiteral("等待"));return;}
                if(es!=QProcess::NormalExit||code!=0){finish(QStringLiteral("下载或校验失败"));return;}
                if(hls&&!QFile::rename(QDir(dir).filePath("partial.mp4"),QDir(dir).filePath("video.mp4"))){finish(QStringLiteral("视频保存失败"));return;}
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
                    if(j.value("state").toString()==QStringLiteral("下载中"))j["state"]=j.value("kind").toString()=="hls"?QStringLiteral("M3U8 已中断，需重新添加任务"):QStringLiteral("等待");
                    if(j.value("state").toString()==QStringLiteral("待扫描"))j["state"]=QStringLiteral("扫描中断 / 未验证");
                    jobs.replace(i,j);
                }}
            }
        }
        auto *layout=new QVBoxLayout(this);
        layout->addWidget(new QLabel(QStringLiteral("每行一个 HTTP/HTTPS、匿名 FTP 或 magnet 链接。M3U8 请用专用按钮。普通链接可附 SHA-256。")));
        layout->addWidget(new QLabel(root));layout->addWidget(input);
        auto *bar=new QHBoxLayout;layout->addLayout(bar);
        auto button=[&](const QString& label){auto *b=new QPushButton(label);bar->addWidget(b);return b;};
        auto *selectEngine=button(QStringLiteral("选择 aria2c"));auto *selectScanner=button(QStringLiteral("选择 clamscan"));
        auto *selectFFmpeg=button(QStringLiteral("选择 FFmpeg"));auto *torrentButton=button(QStringLiteral("添加种子"));auto *hlsButton=button(QStringLiteral("添加 M3U8"));auto *add=button(QStringLiteral("加入队列"));auto *start=button(QStringLiteral("开始/恢复"));auto *stop=button(QStringLiteral("暂停"));auto *retry=button(QStringLiteral("重试失败任务"));
        connections->setRange(1,16);connections->setValue(4);bar->addWidget(connections);
        table->setHorizontalHeaderLabels({QStringLiteral("任务ID"),QStringLiteral("来源"),QStringLiteral("状态")});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);table->setEditTriggers(QAbstractItemView::NoEditTriggers);layout->addWidget(table);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        input->setObjectName("queueInput");table->setObjectName("queueTable");add->setObjectName("queueAdd");
        showRows();
        const auto appDir=QCoreApplication::applicationDirPath();
        auto bundled=[&](const QString& name){auto p=QDir(appDir).filePath(name);return QFileInfo(p).isFile()?p:QString();};
#ifdef Q_OS_WIN
        engine=bundled("aria2c.exe");ffmpeg=bundled("ffmpeg.exe");
#else
        engine=bundled("aria2c");ffmpeg=bundled("ffmpeg");
#endif
        connect(selectFFmpeg,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,QStringLiteral("选择可信 FFmpeg"));if(!p.isEmpty())ffmpeg=p;});
        connect(torrentButton,&QPushButton::clicked,this,[this]{
            if(!storageOk)return;
            for(const auto& path:QFileDialog::getOpenFileNames(this,QStringLiteral("选择种子文件"),QString(),QStringLiteral("Torrent (*.torrent)"))){
                QFile src(path);if(!src.open(QIODevice::ReadOnly)||src.size()>16*1024*1024)continue;
                auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
                auto dir=QDir(root).filePath(id);if(!QDir().mkdir(dir))continue;
                QSaveFile out(QDir(dir).filePath("input.torrent"));auto bytes=src.readAll();
                if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit())continue;
                jobs.append(QJsonObject{{"id",id},{"source",QFileInfo(path).fileName()},{"kind","torrent"},{"sha256",""},{"state",QStringLiteral("等待")}});
            }
            if(save())showRows();
        });
        connect(hlsButton,&QPushButton::clicked,this,[this]{
            if(!storageOk)return;
            if(QMessageBox::question(this,"OpenDownload",QStringLiteral("仅下载有权保存的非 DRM 视频。M3U8 中断后需要重新下载。继续？"))!=QMessageBox::Yes)return;
            bool ok=false;auto source=QInputDialog::getText(this,QStringLiteral("添加 M3U8"),QStringLiteral("HTTPS 播放列表地址"),QLineEdit::Normal,QString(),&ok).trimmed();
            QUrl u(source,QUrl::StrictMode);
            if(!ok||!u.isValid()||u.scheme()!="https"||u.host().isEmpty()||!u.userInfo().isEmpty())return;
            jobs.append(QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"source",source},{"kind","hls"},{"sha256",""},{"state",QStringLiteral("等待")}});
            if(save())showRows();
        });
        connect(retry,&QPushButton::clicked,this,[this]{
            if(!storageOk)return;
            for(const auto& idx:table->selectionModel()->selectedRows()){
                if(idx.row()==active)continue;
                auto j=jobs.at(idx.row()).toObject();auto st=j.value("state").toString();
                if(j.value("kind").toString()!="hls"&&(st==QStringLiteral("下载或校验失败")||st==QStringLiteral("引擎启动失败")))if(!state(idx.row(),QStringLiteral("等待")))return;
            }
        });
        connect(selectEngine,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,QStringLiteral("选择可信 aria2c 可执行文件"));if(!p.isEmpty())engine=p;});
        connect(selectScanner,&QPushButton::clicked,this,[this]{auto p=QFileDialog::getOpenFileName(this,QStringLiteral("选择可信 ClamAV clamscan"));if(!p.isEmpty())scanner=p;});
        connect(add,&QPushButton::clicked,this,[this]{
            if(!storageOk)return;
            QSet<QString> known;for(const auto& v:jobs)known.insert(v.toObject().value("source").toString());
            for(auto line:input->toPlainText().split('\n')){
                auto parts=line.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(parts.isEmpty()||parts.size()>2)continue;
                QUrl u(parts[0],QUrl::StrictMode);auto scheme=u.scheme();
                if(!u.isValid()||!u.userInfo().isEmpty()||(scheme!="http"&&scheme!="https"&&scheme!="ftp"&&scheme!="magnet"))continue;
                if(scheme!="magnet"&&u.host().isEmpty())continue;
                QString hash=parts.size()==2?parts[1].toLower():QString();
                if(!hash.isEmpty()&&(scheme=="magnet"||!QRegularExpression("^[0-9a-f]{64}$").match(hash).hasMatch()))continue;
                if(known.contains(parts[0]))continue;
                known.insert(parts[0]);
                jobs.append(QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"source",parts[0]},{"sha256",hash},{"state",QStringLiteral("等待")}});
            }
            if(save()){showRows();input->clear();}
        });
        connect(start,&QPushButton::clicked,this,[this]{if(stopping&&process)return;paused=false;pump();});
        connect(stop,&QPushButton::clicked,this,[this]{paused=true;if(process){stopping=true;process->terminate();QPointer<QProcess> p(process);QTimer::singleShot(5000,this,[p]{if(p&&p->state()!=QProcess::NotRunning)p->kill();});}});
        if(!storageOk){add->setEnabled(false);start->setEnabled(false);torrentButton->setEnabled(false);hlsButton->setEnabled(false);retry->setEnabled(false);QTimer::singleShot(0,this,[this]{QMessageBox::warning(this,"OpenDownload",QStringLiteral("队列被占用或损坏，禁止覆盖"));});}
    }
    ~EngineDialog() override {
        paused=true;if(process){disconnect(process,nullptr,this,nullptr);process->terminate();if(!process->waitForFinished(3000)){process->kill();process->waitForFinished(3000);}}
        delete lock;
    }
};
