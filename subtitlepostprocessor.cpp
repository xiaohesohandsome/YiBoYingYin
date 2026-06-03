#include "subtitlepostprocessor.h"
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <QRegularExpression>

const QStringList SubtitlePostProcessor::CHINESE_PUNCTUATIONS = {"。", "！", "？", "，", "；", "、"};
const QStringList SubtitlePostProcessor::ENGLISH_PUNCTUATIONS = {".", "!", "?", ",", ";", ":", "'", "\""};

SubtitlePostProcessor::SubtitlePostProcessor(QObject* parent)
    : QObject(parent)
{
}

SubtitlePostProcessor::~SubtitlePostProcessor()
{
}

QString msToTimeStringStatic(qint64 ms) {
    qint64 totalSeconds = ms / 1000;
    qint64 milliseconds = ms % 1000;
    qint64 hours = totalSeconds / 3600;
    qint64 minutes = (totalSeconds % 3600) / 60;
    qint64 seconds = totalSeconds % 60;

    return QString("%1:%2:%3,%4")
        .arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0'))
        .arg(seconds, 2, 10, QChar('0'))
        .arg(milliseconds, 3, 10, QChar('0'));
}

bool SubtitlePostProcessor::process(const QString& inputPath, const QString& outputPath) {
    m_lastError.clear();

    if (!QFile::exists(inputPath)) {
        m_lastError = QString("输入文件不存在: %1").arg(inputPath);
        return false;
    }

    emit progressChanged(0, 100, QStringLiteral("正在解析字幕文件..."));

    QVector<SubtitleEntry> entries = parseSrtFile(inputPath);
    if (entries.isEmpty()) {
        m_lastError = QString("字幕文件解析失败或为空: %1").arg(inputPath);
        return false;
    }

    emit progressChanged(10, 100, QStringLiteral("正在处理字幕..."));

    QVector<SubtitleEntry> processed = processEntries(entries);

    emit progressChanged(90, 100, QStringLiteral("正在保存字幕文件..."));

    if (!writeSrtFile(outputPath, processed)) {
        m_lastError = QString("写入字幕文件失败: %1").arg(outputPath);
        return false;
    }

    emit progressChanged(100, 100, QStringLiteral("处理完成"));
    return true;
}

QVector<SubtitleEntry> SubtitlePostProcessor::processEntries(const QVector<SubtitleEntry>& entries) {
    QVector<SubtitleEntry> result = entries;

    result = traditionalToSimplified(result);

    int progressStep = 100 / 5;
    int progress = 10;

    if (m_duplicateRemovalEnabled) {
        emit progressChanged(progress, 100, QStringLiteral("正在消除重复字幕..."));
        result = removeDuplicates(result);
        progress += progressStep;
    }

    if (m_termReplacementEnabled) {
        emit progressChanged(progress, 100, QStringLiteral("正在进行术语替换..."));
        result = replaceTerms(result);
        progress += progressStep;
    }

    if (m_timelineCorrectionEnabled) {
        emit progressChanged(progress, 100, QStringLiteral("正在进行时间轴修正..."));
        result = correctTimeline(result);
        progress += progressStep;
    }

    if (m_shortSentenceMergeEnabled) {
        emit progressChanged(progress, 100, QStringLiteral("正在合并短句..."));
        result = mergeShortSentences(result);
        progress += progressStep;
    }

    if (m_sentenceSplitEnabled) {
        emit progressChanged(progress, 100, QStringLiteral("正在优化断句..."));
        result = splitSentences(result);
    }

    for (int i = 0; i < result.size(); ++i) {
        result[i].index = i + 1;
    }

    return result;
}

QVector<SubtitleEntry> SubtitlePostProcessor::parseSrtFile(const QString& filePath) {
    QVector<SubtitleEntry> entries;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return entries;
    }

    QTextStream stream(&file);
    QString content = stream.readAll();
    file.close();

    QStringList blocks = content.split(QRegularExpression(QStringLiteral("\\n\\s*\\n")),
                                       Qt::SkipEmptyParts);

    for (const QString& block : blocks) {
        QStringList lines = block.split(QStringLiteral("\n"), Qt::SkipEmptyParts);
        if (lines.size() < 3) continue;

        bool ok;
        int index = lines[0].trimmed().toInt(&ok);
        if (!ok) continue;

        QString timeLine = lines[1].trimmed();
        QStringList timeParts = timeLine.split(QStringLiteral(" --> "));
        if (timeParts.size() != 2) continue;

        qint64 startMs = parseTimeToMs(timeParts[0].trimmed());
        qint64 endMs = parseTimeToMs(timeParts[1].trimmed());

        QString text;
        for (int i = 2; i < lines.size(); ++i) {
            if (!text.isEmpty()) text += QStringLiteral("\n");
            text += lines[i].trimmed();
        }

        if (!text.isEmpty() && endMs > startMs) {
            entries.append(SubtitleEntry(index, startMs, endMs, text));
        }
    }

    return entries;
}

bool SubtitlePostProcessor::writeSrtFile(const QString& filePath,
                                         const QVector<SubtitleEntry>& entries) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream stream(&file);

    for (const SubtitleEntry& entry : entries) {
        stream << entry.index << QStringLiteral("\n");
        stream << msToTimeStringStatic(entry.startTimeMs) << QStringLiteral(" --> ")
               << msToTimeStringStatic(entry.endTimeMs) << QStringLiteral("\n");
        stream << entry.text << QStringLiteral("\n\n");
    }

    file.close();
    return true;
}

qint64 SubtitlePostProcessor::parseTimeToMs(const QString& timeStr) {
    QString ts = timeStr.trimmed();
    ts.replace(QStringLiteral(","), QStringLiteral("."));

    QStringList parts = ts.split(QStringLiteral(":"));
    if (parts.size() != 3) return 0;

    bool ok;
    qint64 hours = parts[0].toInt(&ok);
    if (!ok) return 0;
    qint64 minutes = parts[1].toInt(&ok);
    if (!ok) return 0;

    QStringList secParts = parts[2].split(QStringLiteral("."));
    qint64 seconds = secParts[0].toInt(&ok);
    if (!ok) return 0;
    qint64 milliseconds = (secParts.size() > 1) ? secParts[1].left(3).toInt(&ok) : 0;

    return hours * 3600000 + minutes * 60000 + seconds * 1000 + milliseconds;
}

QVector<SubtitleEntry> SubtitlePostProcessor::removeDuplicates(const QVector<SubtitleEntry>& entries) {
    QVector<SubtitleEntry> result;

    QString lastText;
    qint64 lastEndTime = -1;

    for (const SubtitleEntry& entry : entries) {
        QString currentText = entry.text.trimmed();

        if (currentText == lastText && entry.startTimeMs < lastEndTime + 1000) {
            continue;
        }

        result.append(entry);
        lastText = currentText;
        lastEndTime = entry.endTimeMs;
    }

    return result;
}

QVector<SubtitleEntry> SubtitlePostProcessor::replaceTerms(const QVector<SubtitleEntry>& entries) {
    if (m_termRules.isEmpty()) return entries;

    QVector<SubtitleEntry> result = entries;

    for (auto& entry : result) {
        QString newText = entry.text;
        for (auto it = m_termRules.constBegin(); it != m_termRules.constEnd(); ++it) {
            newText.replace(it.key(), it.value(), Qt::CaseInsensitive);
        }
        entry.text = newText;
    }

    return result;
}

QVector<SubtitleEntry> SubtitlePostProcessor::correctTimeline(const QVector<SubtitleEntry>& entries) {
    if (entries.isEmpty()) return entries;

    QVector<SubtitleEntry> result = entries;

    qint64 minGap = 100;

    for (int i = 1; i < result.size(); ++i) {
        qint64 prevEnd = result[i - 1].endTimeMs;
        qint64 currStart = result[i].startTimeMs;

        if (currStart < prevEnd) {
            qint64 midPoint = (prevEnd + currStart) / 2;
            result[i - 1].endTimeMs = midPoint;
            result[i].startTimeMs = midPoint;
        }
    }

    for (auto& entry : result) {
        if (entry.endTimeMs - entry.startTimeMs < m_minDurationMs) {
            entry.endTimeMs = entry.startTimeMs + m_minDurationMs;
        }
        if (entry.endTimeMs - entry.startTimeMs > m_maxDurationMs) {
            entry.endTimeMs = entry.startTimeMs + m_maxDurationMs;
        }
    }

    return result;
}

QVector<SubtitleEntry> SubtitlePostProcessor::mergeShortSentences(const QVector<SubtitleEntry>& entries) {
    if (entries.isEmpty()) return entries;

    QVector<SubtitleEntry> result;
    SubtitleEntry current = entries[0];

    for (int i = 1; i < entries.size(); ++i) {
        const SubtitleEntry& next = entries[i];
        qint64 duration = next.startTimeMs - current.startTimeMs;
        int totalChars = current.text.length() + next.text.length();

        if (duration < 1500 && totalChars < m_maxCharsPerSubtitle) {
            current.endTimeMs = next.endTimeMs;
            QString currentLast = current.text.trimmed();
            QString nextFirst = next.text.trimmed();
            if (!currentLast.isEmpty() && !currentFirstEndsWithPunctuation(currentLast)
                && !nextFirst.startsWith('[') && !nextFirst.startsWith('(')) {
                current.text += QStringLiteral(" ") + next.text;
            } else {
                current.text += QStringLiteral("\n") + next.text;
            }
        } else {
            result.append(current);
            current = next;
        }
    }

    result.append(current);
    return result;
}

QVector<SubtitleEntry> SubtitlePostProcessor::splitSentences(const QVector<SubtitleEntry>& entries) {
    QVector<SubtitleEntry> result;

    for (const SubtitleEntry& entry : entries) {
        if (entry.text.length() <= m_maxCharsPerSubtitle) {
            result.append(entry);
            continue;
        }

        QVector<QPair<qint64, qint64>> timeRanges;
        QString splitText = splitLongSentence(entry.text, entry.startTimeMs, entry.endTimeMs, timeRanges);

        if (timeRanges.isEmpty()) {
            result.append(entry);
            continue;
        }

        for (int i = 0; i < timeRanges.size(); ++i) {
            QString lineText = splitText.split(QStringLiteral("\n")).value(i);
            if (!lineText.isEmpty()) {
                result.append(SubtitleEntry(result.size() + 1,
                                           timeRanges[i].first,
                                           timeRanges[i].second,
                                           lineText));
            }
        }
    }

    return result;
}

QString SubtitlePostProcessor::splitLongSentence(const QString& text,
                                                  qint64 startMs,
                                                  qint64 endMs,
                                                  QVector<QPair<qint64, qint64>>& timeRanges) {
    QStringList lines = text.split(QStringLiteral("\n"));
    QString allText;
    for (int i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            QString prevLine = lines[i - 1].trimmed();
            QString curLine = lines[i].trimmed();
            if (!prevLine.isEmpty() && !curLine.isEmpty()
                && !prevLine.endsWith(' ') && !curLine.startsWith(' ')
                && !currentFirstEndsWithPunctuation(prevLine)
                && !curLine.startsWith('[') && !curLine.startsWith('(')) {
                allText += QStringLiteral(" ");
            }
        }
        allText += lines[i].trimmed();
    }

    QVector<QString> sentences;

    int currentPos = 0;
    while (currentPos < allText.length()) {
        int splitPoint = findBestSplitPoint(allText.mid(currentPos), m_maxCharsPerSubtitle);

        if (splitPoint <= 0) {
            splitPoint = allText.length() - currentPos;
        }

        sentences.append(allText.mid(currentPos, splitPoint).trimmed());
        currentPos += splitPoint;
    }

    if (sentences.isEmpty()) return text;

    qint64 totalDuration = endMs - startMs;
    int totalWords = 0;
    QVector<int> sentenceWordCounts;
    for (const QString& sent : sentences) {
        int wc = sent.count(' ') + 1;
        sentenceWordCounts.append(wc);
        totalWords += wc;
    }

    QStringList resultLines;
    qint64 elapsedMs = 0;
    for (int i = 0; i < sentences.size(); ++i) {
        qint64 sentenceStart = startMs + elapsedMs;
        qint64 sentenceDuration;
        if (i == sentences.size() - 1) {
            sentenceDuration = endMs - sentenceStart;
        } else if (totalWords > 0) {
            sentenceDuration = static_cast<qint64>(
                totalDuration * static_cast<double>(sentenceWordCounts[i]) / totalWords);
        } else {
            sentenceDuration = totalDuration / sentences.size();
        }
        qint64 sentenceEnd = sentenceStart + sentenceDuration;

        timeRanges.append(QPair<qint64, qint64>(sentenceStart, sentenceEnd));
        resultLines.append(sentences[i]);
        elapsedMs += sentenceDuration;
    }

    return resultLines.join(QStringLiteral("\n"));
}

int SubtitlePostProcessor::findBestSplitPoint(const QString& text, int maxChars) {
    if (text.length() <= maxChars) return text.length();

    for (const QString& punct : CHINESE_PUNCTUATIONS) {
        int pos = text.lastIndexOf(punct, maxChars);
        if (pos > maxChars / 2) {
            return pos + punct.length();
        }
    }

    for (const QString& punct : ENGLISH_PUNCTUATIONS) {
        int pos = text.lastIndexOf(punct, maxChars);
        if (pos > maxChars / 2) {
            return pos + 1;
        }
    }

    int spacePos = text.lastIndexOf(QChar(' '), maxChars);
    if (spacePos > maxChars / 2) {
        return spacePos + 1;
    }

    for (int offset = 1; offset <= 15; ++offset) {
        if (maxChars + offset < text.length()) {
            int forwardSpace = text.indexOf(QChar(' '), maxChars + offset);
            if (forwardSpace > 0 && forwardSpace <= maxChars + offset + 5) {
                return forwardSpace + 1;
            }
        }
        if (maxChars - offset > maxChars / 2) {
            int backwardSpace = text.lastIndexOf(QChar(' '), maxChars - offset);
            if (backwardSpace > 0) {
                return backwardSpace + 1;
            }
        }
    }

    if (maxChars < text.length()) {
        int nextSpace = text.indexOf(QChar(' '), maxChars);
        if (nextSpace > 0 && nextSpace <= maxChars + 20) {
            return nextSpace + 1;
        }
    }

    return maxChars;
}

bool SubtitlePostProcessor::isSentenceEnd(QChar ch) {
    return CHINESE_PUNCTUATIONS.contains(QString(ch)) ||
           ENGLISH_PUNCTUATIONS.contains(QString(ch));
}

bool SubtitlePostProcessor::currentFirstEndsWithPunctuation(const QString& text) {
    if (text.isEmpty()) return false;
    QChar lastChar = text.at(text.length() - 1);
    return isSentenceEnd(lastChar) || lastChar == QChar('-') || lastChar == QChar(',');
}

void SubtitlePostProcessor::addTermRule(const QString& original, const QString& replacement) {
    m_termRules[original] = replacement;
}

void SubtitlePostProcessor::setTermRules(const QHash<QString, QString>& rules) {
    m_termRules = rules;
}

QVector<SubtitleEntry> SubtitlePostProcessor::traditionalToSimplified(const QVector<SubtitleEntry>& entries) {
    if (entries.isEmpty()) return entries;

    static const QHash<QChar, QChar> t2sMap = []() {
        QHash<QChar, QChar> m;
        const char* raw =
            "愛爱罷罢備备筆笔幣币邊边變变便便錶表"
            "蔿拨撥拨佈布參参倉仓嘗尝長长償偿廠厂"
            "徹彻塵尘陳陈遲迟衝冲醜丑出出櫥橱處处"
            "聰聪叢丛從从竄窜達达帶带擔担膽胆當当"
            "黨党導导燈灯鄧邓遞递點点電电墶垫東东"
            "動动鬥斗獨独斷断對对隊队頓顿奪夺鵝鹅"
            "兒儿爾尔發发罰罚閥阀法法飛飞廢废費费"
            "墳坟奮奋憤愤糞粪鳳凤膚肤婦妇復复負负"
            "改改幹干趕赶個个給给鞏巩貢贡構构購购"
            "穀谷顧顾關关觀观館馆慣惯歸归龜龟規规"
            "櫃柜國国過过漢汉號号閤合轟轰紅红後后"
            "鬍胡壺壶滬沪戶户懷怀壞坏歡欢環环還还"
            "換换黃黄會会穫获夥伙幾机擊击際际劍剑"
            "薦荐殭僵獎奖膠胶教教階阶節节潔洁結结"
            "僅尽緊紧進进晉晋經经莖茎驚惊競竞舉举"
            "劇剧據据俱俱卷卷覺觉決决絕绝鈞钧軍军"
            "開开凱凯墾垦懇恳庫库誇夸塊块儈侩寬宽"
            "礦矿歸归擴扩臘腊來来賴赖藍蓝籃篮欄栏"
            "勞劳壘垒類类淚泪裏里禮礼隸隶簾帘聯联"
            "憐怜蓮莲戀恋煉炼練练糧粮兩辆涼凉輛辆"
            "瞭了臨临鄰邻靈灵嶺岭餾馏龍龙婁娄樓楼"
            "蘚芦壚卢廬庐蘆芦爐炉陸陆驢驴亂乱倫伦"
            "輪轮論论羅罗邏逻媽妈碼码嗎吗買卖麥麦"
            "賣卖脈脉滿满貓猫麼么沒门門门悶闷們们"
            "夢梦彌弥秘秘覓觅綿绵緬缅廟庙滅灭憫悯"
            "閩闽鳴鸣銘铭謬谬畝亩納纳難难腦脑惱恼"
            "鬧闹餒馁釀酿鳥鸟聶聂鎳镍寧宁努努諾诺"
            "歐欧嘔呕盤盘賠赔噴喷騰腾鵬鹏匹匹騙骗"
            "頻频貧贫蘋苹憑凭評评潑泼撲扑鋪铺樸朴"
            "僕仆啓启氣气棄弃遷迁簽签千千潛潜淺浅"
            "譴谴槍枪強强牆墙悄悄橋桥竅窍竊窃親亲"
            "寢寝慶庆窮穷瓊琼區区軀躯驅驱圈圈權权"
            "勸劝確确讓让饒饶熱热認认榮荣絨绒軟软"
            "銳锐閏闰潤润灑洒賽赛傘伞喪丧掃扫澀涩"
            "殺杀曬晒篩筛刪删閃闪陝陕善善設设紳绅"
            "聲声勝胜聖师師狮獅濕湿時时識识實实適适"
            "勢势釋释飾饰視视試试壽寿獸兽樹树數数"
            "帥帅雙双誰谁水水順顺說说絲丝私私思思"
            "肅肃雖虽隨随孫孙損损縮缩鎖锁態态攤摊"
            "灘滩談谈歎叹湯汤騰腾謄誊題体條条鐵铁"
            "聽听銅铜統统圖图團团塗涂推推頽颓袒袒"
            "蛻蜕託托馱驮駝驼妥妥灣湾萬万網网為为"
            "圍围唯唯偽伪違违韋韦衛卫溫温聞闻問问"
            "無无蕪芜烏乌惡恶務务誤误襪袜犧牺習习"
            "席席戲戏細细蝦虾轄辖峽峡狹狭嚇吓轄辖"
            "鮮鲜纖纤賢贤閑闲見间劍剑漸渐將将漿浆"
            "醬酱膠胶較较叫叫節节階阶覺觉觸触計计"
            "記记際际繼继寂寂價价駕驾假假堅坚間间"
            "艦舰劍剑漸渐將将漿浆醬酱膠胶較较叫叫"
            "街街節节階阶覺觉觸触計计記记際际繼继"
            "價价駕驾假假堅坚艦舰鑒鉴踐践鍵键漸渐"
            "將将槍枪強强牆墙悄悄橋桥竅窍竊窃親亲"
            "寢寝慶庆窮穷瓊琼區区驅驱權权勸劝確确"
            "讓让饒饶熱热認认榮荣絨绒軟软銳锐閏闰"
            "潤润灑洒賽赛傘伞喪丧掃扫澀涩殺杀曬晒"
            "篩筛刪删閃闪陝陕設设紳绅聲声勝胜聖师"
            "獅狮濕湿時时識识實实適适勢势釋释飾饰"
            "視视試试壽寿獸兽樹树數数帥帅雙双誰谁"
            "順顺說说絲丝肅肃雖虽隨随孫孙損损縮缩"
            "鎖锁態态攤摊灘滩談谈歎叹湯汤騰腾謄誊"
            "題体條条鐵铁聽听銅铜統统圖图團团塗涂"
            "頽颓蛻蜕託托馱驮駝驼灣湾萬万網网為为"
            "圍围偽伪違违韋韦衛卫溫温聞闻問问無无"
            "蕪芜烏乌惡恶務务誤误襪袜犧牺習习戲戏"
            "細细蝦虾轄辖峽峡狹狭嚇吓鮮鲜纖纤賢贤"
            "閑闲險险響响蕭萧協协攜携寫写褻亵興兴"
            "虛虚須须許许敘叙續续緒绪軒轩懸悬選选"
            "旋旋學学勛勋詢询訓训訊讯遜逊壓压鴉鸦"
            "鴨鸭牙牙亜亚嚴严鹽盐閹阉顔颜閻阎驗验"
            "豔艳陽阳養养樣样堑堑藥药爺爷業业葉叶"
            "頁页醫医義义藝艺議谒議议譯译陰阴銀银"
            "飲饮隱隐櫻樱應应營营譽誉雍雍擁拥踴踊"
            "湧涌優优憂忧郵邮鈾铀猶犹遊游輿舆漁鱼"
            "魚鱼娛娱與与嶼屿語语玉玉馭驭鵲鹊譽誉"
            "預预淵渊冤冤園园員员圓圆緣缘遠远苑苑"
            "願愿約约躍跃雲云運运雜杂災灾載载暫暂"
            "贊赞髒脏鑿凿竈灶擇择澤泽賊贼贈赠紮扎"
            "債债佔占戰战站站丈丈賬账障障針针偵侦"
            "貞贞陣阵鎮镇震震爭争徵征癥症證证政政"
            "幟帜織织職职執执紙纸指指製制質质滯滞"
            "鐘钟種种眾众周周軸轴皺皱晝昼駐驻貯贮"
            "鑄铸築筑專专磚砖轉传賺赚莊庄裝装壯壮"
            "狀状墜坠準准濁浊總总鑽钻";
        QString data = QString::fromUtf8(raw);
        for (int i = 0; i + 1 < data.size(); i += 2) {
            m[data[i]] = data[i + 1];
        }
        return m;
    }();

    QVector<SubtitleEntry> result = entries;
    for (auto& entry : result) {
        QString simplified;
        simplified.reserve(entry.text.size());
        for (const QChar& ch : entry.text) {
            auto it = t2sMap.find(ch);
            if (it != t2sMap.end()) {
                simplified += it.value();
            } else {
                simplified += ch;
            }
        }
        entry.text = simplified;
    }
    return result;
}
