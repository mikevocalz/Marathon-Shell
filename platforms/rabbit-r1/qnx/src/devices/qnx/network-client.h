#pragma once
#include "radio/scan-service.h"
#include <QElapsedTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <algorithm>

class NetworkClient {
    scan_endpoint *endpoint=nullptr;
    QElapsedTimer elapsed;
    static QString label(const soc1_ap &ap){
        if(!ap.length) return QStringLiteral("Hidden network");
        QByteArray bytes(reinterpret_cast<const char *>(ap.ssid),ap.length);
        QString text=QString::fromUtf8(bytes);
        bool valid=text.toUtf8()==bytes && !text.trimmed().isEmpty();
        for(const auto ch:text)
            if(ch.category()==QChar::Other_Control || ch.category()==QChar::Other_Format ||
               ch.category()==QChar::Separator_Line || ch.category()==QChar::Separator_Paragraph)
                valid=false;
        return valid?text:QStringLiteral("SSID  ")+QString::fromLatin1(bytes.toHex());
    }
public:
    NetworkClient()=default;
    NetworkClient(const NetworkClient &)=delete;
    NetworkClient &operator=(const NetworkClient &)=delete;
    ~NetworkClient(){close();}
    void close(){
        if(endpoint){
            scan_abandon(endpoint);
            munmap(endpoint,sizeof(*endpoint));
            endpoint=nullptr;
        }
        elapsed.invalidate();
    }
    bool available(){
        if(!endpoint) endpoint=scan_open(0);
        if(scan_fresh(endpoint,scan_time())) return true;
        close();return false;
    }
    bool begin(){
        if(!available() || !scan_claim(endpoint,SCAN_IDLE,SCAN_REQUEST)) return false;
        elapsed.start();return true;
    }
    QVariantMap poll(){
        QVariantMap answer{{"state",-1}};
        if(!elapsed.isValid() || elapsed.elapsed()>8500 || !available()){close();return answer;}
        auto state=scan_state_of(endpoint);
        if(state==SCAN_REQUEST || state==SCAN_BUSY) return {{"state",0}};
        if(state==SCAN_RESULTS && endpoint->result.count<=32){
            auto list=endpoint->result;
            std::stable_sort(list.ap,list.ap+list.count,[](const soc1_ap &a,const soc1_ap &b){
                return (a.rcpi<=220?a.rcpi+1:0)>(b.rcpi<=220?b.rcpi+1:0);
            });
            QVariantList rows;
            for(unsigned i=0;i<list.count;i++){
                const auto &ap=list.ap[i];
                if(ap.length>32 || !ap.channel || ap.channel>165 || ap.privacy>1 || ap.rsn>1){
                    close();return answer;
                }
                QString info=ap.channel>14?QStringLiteral("5 GHz"):QStringLiteral("2.4 GHz");
                info+=ap.privacy || ap.rsn?QStringLiteral("   Secured"):QStringLiteral("   Open");
                if(ap.rcpi<=220) info+=QStringLiteral("   %1 dBm").arg(int(ap.rcpi)/2-110);
                rows.append(QVariantMap{{"name",label(ap)},{"detail",info}});
            }
            answer={{"state",1},{"rows",rows}};
        }
        close();return answer;
    }
};
