#include "wikitext.h"

#include <QRegularExpression>
#include <QVector>

#include <algorithm>

namespace wikitools {
namespace {

const QString kDanbooruBase=QStringLiteral("https://danbooru.donmai.us/");

QString inlineDtext(const QString& raw)
{
    struct Link {
        QString html;
    };
    QVector<Link> links;
    QString text=raw;
    auto placeholder=[&links](const QString& html){
        links.append({html});
        return QStringLiteral("\x01%1\x02").arg(links.size()-1);
    };

    // [[tag]] / [[tag|label]]
    {
        static const QRegularExpression re(QStringLiteral(R"(\[\[([^\]|]+)(?:\|([^\]]+))?\]\])"));
        QRegularExpressionMatchIterator it=re.globalMatch(text);
        QString out;
        int last=0;
        while(it.hasNext()){
            const QRegularExpressionMatch match=it.next();
            const QString target=match.captured(1).trimmed();
            QString label=match.captured(2).trimmed();
            if(label.isEmpty())
                label=match.captured(1).trimmed();
            QString hrefTarget=target;
            hrefTarget.replace(QLatin1Char(' '),QLatin1Char('_'));
            const QString href=QStringLiteral("/wiki_pages/")
                +QString::fromLatin1(QUrl::toPercentEncoding(hrefTarget));
            out+=text.mid(last,match.capturedStart()-last);
            out+=placeholder(QStringLiteral("<a href=\"%1\">%2</a>")
                                 .arg(href,label.toHtmlEscaped()));
            last=match.capturedEnd();
        }
        out+=text.mid(last);
        text=out;
    }

    // "label":[https://...]
    {
        static const QRegularExpression re(
            QStringLiteral(R"re("([^"]+)":(https?://[^\s]+))re"));
        QRegularExpressionMatchIterator it=re.globalMatch(text);
        QString out;
        int last=0;
        while(it.hasNext()){
            const QRegularExpressionMatch match=it.next();
            const QString label=match.captured(1);
            const QString url=match.captured(2);
            out+=text.mid(last,match.capturedStart()-last);
            out+=placeholder(QStringLiteral("<a href=\"%1\">%2</a>")
                                 .arg(url.toHtmlEscaped(),label.toHtmlEscaped()));
            last=match.capturedEnd();
        }
        out+=text.mid(last);
        text=out;
    }

    // !post #123
    {
        static const QRegularExpression re(QStringLiteral(R"(!post\s*#(\d+))"));
        QRegularExpressionMatchIterator it=re.globalMatch(text);
        QString out;
        int last=0;
        while(it.hasNext()){
            const QRegularExpressionMatch match=it.next();
            const QString id=match.captured(1);
            out+=text.mid(last,match.capturedStart()-last);
            out+=placeholder(QStringLiteral("<a href=\"/posts/%1\">post #%1</a>")
                                 .arg(id.toHtmlEscaped()));
            last=match.capturedEnd();
        }
        out+=text.mid(last);
        text=out;
    }

    QString escaped=text.toHtmlEscaped();
    escaped.replace(QStringLiteral("&amp;#"),QStringLiteral("#"));
    // Simple DText inline formatting.
    auto replacePair=[&escaped](const QString& open,const QString& close,
                                const QString& htmlOpen,const QString& htmlClose){
        escaped.replace(QRegularExpression(QStringLiteral("\\[%1\\]").arg(open),
                                           QRegularExpression::CaseInsensitiveOption),htmlOpen);
        escaped.replace(QRegularExpression(QStringLiteral("\\[/%1\\]").arg(open),
                                           QRegularExpression::CaseInsensitiveOption),htmlClose);
        Q_UNUSED(close);
    };
    replacePair(QStringLiteral("b"),QString(),QStringLiteral("<b>"),QStringLiteral("</b>"));
    replacePair(QStringLiteral("i"),QString(),QStringLiteral("<i>"),QStringLiteral("</i>"));
    replacePair(QStringLiteral("u"),QString(),QStringLiteral("<u>"),QStringLiteral("</u>"));
    replacePair(QStringLiteral("s"),QString(),QStringLiteral("<s>"),QStringLiteral("</s>"));
    replacePair(QStringLiteral("code"),QString(),QStringLiteral("<code>"),QStringLiteral("</code>"));
    replacePair(QStringLiteral("spoiler"),QString(),QStringLiteral("<span>"),QStringLiteral("</span>"));
    // Templates ({{...}}) have no meaning outside Danbooru: keep the text but
    // drop the braces so the reader still sees the useful part.
    escaped.replace(QRegularExpression(QStringLiteral(R"(\{\{([^{}]*)\}\})")),
                    QStringLiteral("\\1"));

    for(int i=0;i<links.size();++i)
        escaped.replace(QStringLiteral("\x01%1\x02").arg(i),links[i].html);
    return escaped;
}

} // namespace

QUrl absoluteUrl(const QString& raw,const QUrl& base)
{
    const QString trimmed=raw.trimmed();
    QUrl url(trimmed.startsWith(QStringLiteral("//"))
                 ?QStringLiteral("https:")+trimmed:trimmed);
    if(url.isRelative()){
        const QUrl fromBase=base.isEmpty()?QUrl(kDanbooruBase):base;
        url=fromBase.resolved(url);
    }
    return url;
}

QString wikiTagFromUrl(const QUrl& url)
{
    if(!url.isValid())
        return QString();
    const QString scheme=url.scheme().toLower();
    if(!scheme.isEmpty()&&scheme!=QStringLiteral("https")&&scheme!=QStringLiteral("http"))
        return QString();
    const QString host=url.host().toLower();
    if(!host.isEmpty()&&host!=QStringLiteral("danbooru.donmai.us"))
        return QString();
    QString path=url.path();
    if(!path.startsWith(QStringLiteral("/wiki_pages/")))
        return QString();
    QString title=QUrl::fromPercentEncoding(path.mid(12).toUtf8());
    while(title.endsWith(QLatin1Char('/')))
        title.chop(1);
    title.replace(QLatin1Char('_'),QLatin1Char(' '));
    return title.trimmed();
}

QString wikiPostIdFromUrl(const QUrl& url)
{
    if(!url.isValid())
        return QString();
    const QString scheme=url.scheme().toLower();
    if(!scheme.isEmpty()&&scheme!=QStringLiteral("https")&&scheme!=QStringLiteral("http"))
        return QString();
    const QString host=url.host().toLower();
    if(!host.isEmpty()&&host!=QStringLiteral("danbooru.donmai.us"))
        return QString();
    static const QRegularExpression re(QStringLiteral(R"(^/posts/(\d+)/?$)"));
    const QRegularExpressionMatch match=re.match(url.path());
    return match.hasMatch()?match.captured(1):QString();
}

QString sanitizeHtml(const QString& html)
{
    QString out=html;
    const auto removeElement=[&out](const QString& tag){
        out.remove(QRegularExpression(QStringLiteral("<%1\\b[^>]*>.*?</%1\\s*>").arg(tag),
                                      QRegularExpression::CaseInsensitiveOption
                                          |QRegularExpression::DotMatchesEverythingOption));
    };
    removeElement(QStringLiteral("script"));
    removeElement(QStringLiteral("style"));
    removeElement(QStringLiteral("noscript"));
    removeElement(QStringLiteral("iframe"));
    removeElement(QStringLiteral("object"));
    removeElement(QStringLiteral("embed"));
    out.remove(QRegularExpression(QStringLiteral("<link\\b[^>]*>"),
                                  QRegularExpression::CaseInsensitiveOption));
    out.remove(QRegularExpression(QStringLiteral("<meta\\b[^>]*>"),
                                  QRegularExpression::CaseInsensitiveOption));
    // Drop every on*= event handler attribute.
    out.remove(QRegularExpression(QStringLiteral(R"(\s+on[a-zA-Z]+\s*=\s*("[^"]*"|'[^']*'|[^\s>]+))"),
                                  QRegularExpression::CaseInsensitiveOption));
    out.replace(QRegularExpression(QStringLiteral(R"(javascript:)"),
                                   QRegularExpression::CaseInsensitiveOption),
                QStringLiteral("#"));
    return out;
}

QString elementInnerHtml(const QString& html,const QString& id)
{
    const QString escapedId=QRegularExpression::escape(id);
    const QRegularExpression openRe(
        QStringLiteral("<div\\b[^>]*\\bid\\s*=\\s*[\"']%1[\"'][^>]*>").arg(escapedId),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch open=openRe.match(html);
    if(!open.hasMatch())
        return QString();
    const int start=open.capturedEnd();
    int depth=1;
    static const QRegularExpression tagRe(QStringLiteral("<div\\b[^>]*>|</div\\s*>"),
                                          QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatchIterator it=tagRe.globalMatch(html,start);
    while(it.hasNext()){
        const QRegularExpressionMatch match=it.next();
        const QString tag=match.captured(0);
        if(tag.startsWith(QStringLiteral("</")))
            --depth;
        else if(!tag.endsWith(QStringLiteral("/>")))
            ++depth;
        if(depth==0)
            return html.mid(start,match.capturedStart()-start);
    }
    return html.mid(start);
}

QString bodyInnerHtml(const QString& html)
{
    static const QRegularExpression re(
        QStringLiteral("<body\\b[^>]*>(.*?)</body\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            |QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match=re.match(html);
    if(match.hasMatch())
        return match.captured(1);
    return html;
}

QString dtextToHtml(const QString& dtext)
{
    QString text=dtext;
    text.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'),QLatin1Char('\n'));
    const QStringList lines=text.split(QLatin1Char('\n'));
    QString html;
    QStringList paragraph;
    QString listTag;
    auto flushParagraph=[&]{
        if(paragraph.isEmpty())
            return;
        html+=QStringLiteral("<p>")+paragraph.join(QStringLiteral("<br>"))+QStringLiteral("</p>");
        paragraph.clear();
    };
    auto flushList=[&]{
        if(listTag.isEmpty())
            return;
        html+=QStringLiteral("</%1>").arg(listTag);
        listTag.clear();
    };
    static const QRegularExpression headingRe(QStringLiteral(R"(^\s*h([1-6])\.\s*(.*)$)"));
    static const QRegularExpression listRe(QStringLiteral(R"(^\s*([*#]+)\s+(.*)$)"));
    for(const QString& line:lines){
        if(line.trimmed().isEmpty()){
            flushParagraph();
            flushList();
            continue;
        }
        const QRegularExpressionMatch heading=headingRe.match(line);
        if(heading.hasMatch()){
            flushParagraph();
            flushList();
            const QString tag=QStringLiteral("h")+heading.captured(1);
            html+=QStringLiteral("<%1>%2</%1>").arg(tag,inlineDtext(heading.captured(2)));
            continue;
        }
        const QRegularExpressionMatch list=listRe.match(line);
        if(list.hasMatch()){
            flushParagraph();
            const QString marker=list.captured(1);
            const QString wanted=marker.endsWith(QLatin1Char('#'))
                ?QStringLiteral("ol"):QStringLiteral("ul");
            if(listTag!=wanted){
                flushList();
                listTag=wanted;
                html+=QStringLiteral("<%1>").arg(listTag);
            }
            html+=QStringLiteral("<li>")+inlineDtext(list.captured(2))+QStringLiteral("</li>");
            continue;
        }
        flushList();
        paragraph.append(inlineDtext(line));
    }
    flushParagraph();
    flushList();
    return html;
}

QString wrapPageHtml(const QString& bodyHtml)
{
    return QStringLiteral(
        "<html><head><meta charset=\"utf-8\"><style>"
        "body{font-family:'Ubuntu','Segoe UI',sans-serif;font-size:13pt;color:#f0f0f0;}"
        "a{color:#7ddc9f;}"
        "h1{font-size:22pt;color:#56c8ff;}"
        "h2{font-size:18pt;color:#9ad7ff;}"
        "h3{font-size:15pt;color:#9ad7ff;}"
        "h4{font-size:14pt;color:#9ad7ff;}"
        "h5{font-size:12pt;color:#9ad7ff;}"
        "h6{font-size:11pt;color:#9ad7ff;}"
        "blockquote{margin-left:16px;border-left:3px solid #4c399e;padding-left:8px;}"
        "pre,code{background-color:#1a1a1a;color:#e0e0e0;}"
        "</style></head><body>%1</body></html>")
        .arg(bodyHtml);
}

QStringList imageSources(const QString& html)
{
    QStringList out;
    static const QRegularExpression re(QStringLiteral(R"(<img\b[^>]*?\bsrc\s*=\s*["']([^"']+)["'])"),
                                       QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatchIterator it=re.globalMatch(html);
    while(it.hasNext()){
        const QString src=it.next().captured(1).trimmed();
        if(!src.isEmpty()&&!out.contains(src))
            out.append(src);
    }
    return out;
}

QHash<QString,QString> imagePostUrls(const QString& html,const QString& baseUrl)
{
    QHash<QString,QString> out;
    static const QRegularExpression re(
        QStringLiteral(R"(<a\b[^>]*\bhref\s*=\s*["']([^"']+)["'][^>]*>\s*<img\b[^>]*\bsrc\s*=\s*["']([^"']+)["'])"),
        QRegularExpression::CaseInsensitiveOption);
    const QUrl base(baseUrl.isEmpty()?QStringLiteral("https://danbooru.donmai.us/"):baseUrl);
    QRegularExpressionMatchIterator it=re.globalMatch(html);
    while(it.hasNext()){
        const QRegularExpressionMatch match=it.next();
        const QUrl post=absoluteUrl(match.captured(1),base);
        if(wikiPostIdFromUrl(post).isEmpty())
            continue;
        const QUrl image=absoluteUrl(match.captured(2),base);
        const QString imageUrl=image.toString();
        const QString postUrl=post.toString();
        if(!imageUrl.isEmpty()&&!postUrl.isEmpty())
            out.insert(imageUrl,postUrl);
    }
    return out;
}

QString rewriteImageSources(const QString& html,const QHash<QString,QString>& mapping)
{
    if(mapping.isEmpty())
        return html;
    static const QRegularExpression re(QStringLiteral(R"((<img\b[^>]*?\bsrc\s*=\s*["'])([^"']+)(["']))"),
                                       QRegularExpression::CaseInsensitiveOption);
    QString out;
    int last=0;
    QRegularExpressionMatchIterator it=re.globalMatch(html);
    while(it.hasNext()){
        const QRegularExpressionMatch match=it.next();
        const QString src=match.captured(2).trimmed();
        if(!mapping.contains(src))
            continue;
        out+=html.mid(last,match.capturedStart()-last);
        out+=match.captured(1)+mapping.value(src)+match.captured(3);
        last=match.capturedEnd();
    }
    out+=html.mid(last);
    return out;
}

QString formatWikiBody(const QString& bodyHtml,int columns,int maxImagePx)
{
    if(columns<1)
        columns=1;
    static const QRegularExpression galleryRe(
        QStringLiteral("<media-gallery\\b[^>]*>(.*?)</media-gallery\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            |QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression articleRe(
        QStringLiteral("<article\\b[^>]*>(.*?)</article\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            |QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression imgRe(
        QStringLiteral("<img\\b[^>]*>"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression srcRe(
        QStringLiteral("\\bsrc\\s*=\\s*[\"']([^\"']+)[\"']"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression widthRe(
        QStringLiteral("\\bwidth\\s*=\\s*[\"']?(\\d+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression heightRe(
        QStringLiteral("\\bheight\\s*=\\s*[\"']?(\\d+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression captionRe(
        QStringLiteral("<div\\b[^>]*class\\s*=\\s*[\"'][^\"']*media-embed-caption"
                       "[^\"']*[\"'][^>]*>(.*?)</div\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            |QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression linkRe(
        QStringLiteral("<a\\b[^>]*\\bhref\\s*=\\s*[\"']([^\"']+)[\"']"),
        QRegularExpression::CaseInsensitiveOption);

    QString out;
    int last=0;
    QRegularExpressionMatchIterator it=galleryRe.globalMatch(bodyHtml);
    while(it.hasNext()){
        const QRegularExpressionMatch gallery=it.next();
        out+=bodyHtml.mid(last,gallery.capturedStart()-last);
        const QString content=gallery.captured(1);
        QStringList cells;
        QRegularExpressionMatchIterator articles=articleRe.globalMatch(content);
        while(articles.hasNext()){
            const QString article=articles.next().captured(1);
            const QRegularExpressionMatch img=imgRe.match(article);
            if(!img.hasMatch())
                continue;
            const QString imgTag=img.captured(0);
            const QRegularExpressionMatch src=srcRe.match(imgTag);
            if(!src.hasMatch())
                continue;
            int w=widthRe.match(imgTag).captured(1).toInt();
            int h=heightRe.match(imgTag).captured(1).toInt();
            int dw=w,dh=h;
            if(w>0&&h>0){
                const double scale=std::min({double(maxImagePx)/double(w),
                                             double(maxImagePx)/double(h),1.0});
                dw=std::max(1,int(w*scale+0.5));
                dh=std::max(1,int(h*scale+0.5));
            }else if(w>maxImagePx){
                dw=maxImagePx;
            }else if(h>maxImagePx){
                dh=maxImagePx;
            }
            QString caption=captionRe.match(article).captured(1).trimmed();
            QString href=linkRe.match(article).captured(1);
            QString cell=QStringLiteral("<td align=\"center\" valign=\"top\" width=\"%1%\">")
                             .arg(100/columns);
            if(!href.isEmpty())
                cell+=QStringLiteral("<a href=\"%1\">").arg(href.toHtmlEscaped());
            cell+=QStringLiteral("<img src=\"%1\"").arg(src.captured(1).toHtmlEscaped());
            if(dw>0)
                cell+=QStringLiteral(" width=\"%1\"").arg(dw);
            if(dh>0)
                cell+=QStringLiteral(" height=\"%1\"").arg(dh);
            cell+=QLatin1Char('>');
            if(!href.isEmpty())
                cell+=QStringLiteral("</a>");
            if(!caption.isEmpty())
                cell+=QStringLiteral("<br><span style=\"font-size:9pt;color:#b8b8b8;\">")
                      +caption+QStringLiteral("</span>");
            cell+=QStringLiteral("</td>");
            cells.append(cell);
        }
        if(cells.isEmpty()){
            out+=gallery.captured(0);
        }else{
            out+=QStringLiteral("<table width=\"96%\" cellspacing=\"0\" cellpadding=\"2\" border=\"0\">");
            for(int i=0;i<cells.size();i+=columns){
                out+=QStringLiteral("<tr>");
                for(int c=0;c<columns;++c){
                    if(i+c<cells.size())
                        out+=cells[i+c];
                    else
                        out+=QStringLiteral("<td width=\"%1%\">&nbsp;</td>").arg(100/columns);
                }
                out+=QStringLiteral("</tr>");
            }
            out+=QStringLiteral("</table>");
        }
        last=gallery.capturedEnd();
    }
    out+=bodyHtml.mid(last);
    return out;
}

} // namespace wikitools
