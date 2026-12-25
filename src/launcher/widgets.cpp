#include "launcher/widgets.h"
#include <algorithm>
#include <QAccessible>
#include <QButtonGroup>
#include <QDesktopServices>
#include <QEvent>
#include <QGridLayout>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>
#include "launcher/texts.h"
#include "launcher/theme.h"

namespace xmn::launcher {
namespace {
// Left to right, wrapping, one row height per line.
class FlowLayout : public QLayout {
public:
    ~FlowLayout() override { while (auto* item = FlowLayout::takeAt(0)) delete item; }
    void addItem(QLayoutItem* item) override { items_.append(item); }
    int count() const override { return int(items_.size()); }
    QLayoutItem* itemAt(int i) const override { return items_.value(i); }
    QLayoutItem* takeAt(int i) override { return i >= 0 && i < items_.size() ? items_.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange({0, 0, width, 0}, false); }
    void setGeometry(const QRect& r) override { QLayout::setGeometry(r); arrange(r, true); }
    QSize sizeHint() const override {
        QSize s;
        for (const auto* item : items_) if (!item->isEmpty()) s = {s.width() + item->sizeHint().width() + kGap, std::max(s.height(), item->sizeHint().height())};
        return s;
    }
    QSize minimumSize() const override {
        QSize s;
        for (const auto* item : items_) s = s.expandedTo(item->minimumSize());
        return s;
    }
private:
    static constexpr int kGap = 10;
    int arrange(const QRect& r, bool apply) const {
        int y = r.y();
        for (qsizetype first = 0; first < items_.size();) {
            int x = r.x(), height = 0;
            qsizetype end = first;
            for (; end < items_.size(); ++end) {
                if (items_[end]->isEmpty()) continue;
                const QSize hint = items_[end]->sizeHint();
                if (x > r.x() && x + hint.width() > r.x() + r.width()) break;
                x += hint.width() + kGap;
                height = std::max(height, hint.height());
            }
            x = r.x();
            for (; apply && first < end; ++first) {
                if (items_[first]->isEmpty()) continue;
                const QSize hint = items_[first]->sizeHint().boundedTo({r.width(), height});
                items_[first]->setGeometry({{x, y + (height - hint.height()) / 2}, hint});
                x += hint.width() + kGap;
            }
            first = end;
            y += height + (height ? kGap : 0);
        }
        return std::max(0, y - kGap - r.y());
    }
    QList<QLayoutItem*> items_;
};
} // namespace

Stripe::Stripe(QWidget* parent) : QWidget(parent) { setFixedHeight(5); }
void Stripe::paintEvent(QPaintEvent*) {
    QPainter p(this);
    QLinearGradient colors(0, 0, width(), 0);
    colors.setColorAt(0, QColor("#1f5f9e"));
    colors.setColorAt(0.55, QColor("#4fa3c7"));
    colors.setColorAt(1, QColor("#e39a3b"));
    p.fillRect(rect(), colors);
}

Hero::Hero(QWidget* parent) : QWidget(parent) {}
void Hero::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(rect(), 12, 12);
    p.setClipPath(clip);
    // Fills the box; what does not fit is cut off at the top or on the left.
    const QSize art = QSize(1600, 600).scaled(size(), Qt::KeepAspectRatioByExpanding);
    if (art_.isNull() || art_.deviceIndependentSize().toSize() != art) art_ = svg_pixmap(":/art/dusk.svg", art, devicePixelRatioF());
    p.drawPixmap(width() - art.width(), height() - art.height(), art_);
    QLinearGradient shade(0, 0, width() * 0.7, 0); // keeps the text readable
    shade.setColorAt(0, QColor(9, 17, 28, 235));
    shade.setColorAt(0.5, QColor(9, 17, 28, 150));
    shade.setColorAt(1, QColor(9, 17, 28, 0));
    p.fillRect(rect(), shade);
}

Toggle::Toggle(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(Toggle::sizeHint());
}
void Toggle::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const QRectF track(4, 5, width() - 8, height() - 10);
    p.setPen(isChecked() ? QPen(Qt::NoPen) : QPen(t.control, 1.5));
    p.setBrush(!isEnabled() ? t.border : isChecked() ? t.accent : t.raised);
    p.drawRoundedRect(track, track.height() / 2, track.height() / 2);
    const double d = track.height() - 6;
    p.setPen(Qt::NoPen);
    p.setBrush(isChecked() ? t.on_accent : t.control);
    p.drawEllipse(QRectF(isChecked() ? track.right() - d - 3 : track.left() + 3, track.top() + 3, d, d));
    if (hasFocus()) {
        p.setPen(QPen(t.focus, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), height() / 2.0, height() / 2.0);
    }
}

Choice::Choice(QWidget* parent) : QComboBox(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizeAdjustPolicy(QComboBox::AdjustToContents);
    setMaxVisibleItems(14);
}
QSize Choice::sizeHint() const {
    int w = 0;
    for (int i = 0; i < count(); ++i) w = std::max(w, fontMetrics().horizontalAdvance(itemText(i)));
    return {std::clamp(w + 54, 190, 380), 38};
}
void Choice::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const bool focus = hasFocus();
    const double inset = focus ? 1 : 0.5;
    p.setPen(QPen(focus ? t.focus : isEnabled() ? t.control : t.border, focus ? 2 : 1));
    p.setBrush(isEnabled() ? t.raised : t.surface);
    p.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), 7, 7);
    p.setPen(isEnabled() ? t.text : t.muted);
    const QRect text = rect().adjusted(12, 0, -34, 0);
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(currentText(), Qt::ElideRight, text.width()));
    p.setPen(QPen(isEnabled() ? t.muted : t.border, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF c(width() - 20, height() / 2.0);
    p.drawPolyline(QPolygonF({c + QPointF(-5, -2.5), c + QPointF(0, 2.5), c + QPointF(5, -2.5)}));
}
void Choice::wheelEvent(QWheelEvent* e) { hasFocus() ? QComboBox::wheelEvent(e) : e->ignore(); }

Segmented::Segmented(const QStringList& options, QWidget* parent) : QWidget(parent), group_(new QButtonGroup(this)) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    for (int i = 0; i < options.size(); ++i) {
        auto* b = new QPushButton(options[i]);
        b->setCheckable(true);
        b->setProperty("segment", i == 0 ? "first" : i + 1 == options.size() ? "last" : "true");
        group_->addButton(b, i);
        row->addWidget(b);
    }
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
void Segmented::set_index(int index) { if (auto* b = group_->button(index)) b->setChecked(true); }
void Segmented::on_change(std::function<void(int)> f) {
    connect(group_, &QButtonGroup::idToggled, this, [f = std::move(f)](int id, bool on) { if (on) f(id); });
}
void Segmented::set_accessible_name(const QString& name) {
    setAccessibleName(name);
    for (auto* b : group_->buttons()) b->setAccessibleName(name + ": " + b->text());
}

Tile::Tile(const char* icon_name, const QString& title, const QString& text, QWidget* parent) : QAbstractButton(parent), icon_(icon_name), description_(text) {
    setText(title);
    setAccessibleDescription(text);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}
int Tile::height_at(int width) const {
    const int text_width = std::max(80, width - 58 - 12);
    return std::max(72, 12 + 22 + fontMetrics().boundingRect(0, 0, text_width, 1000, Qt::TextWordWrap, description_).height() + 14);
}
bool Tile::event(QEvent* e) {
    if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
    return QAbstractButton::event(e);
}
void Tile::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& t = theme();
    const bool on = isCheckable() && isChecked();
    const double pen = hasFocus() || on ? 2.5 : 1;
    p.setPen(QPen(hasFocus() ? t.focus : on ? t.accent : isEnabled() && underMouse() ? t.accent_text : t.border, pen));
    p.setBrush(isDown() ? t.border : t.surface);
    p.drawRoundedRect(QRectF(rect()).adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2), 10, 10);
    if (isCheckable()) {
        const QRectF mark(20, 13, 18, 18);
        p.setPen(QPen(on ? t.accent : t.control, 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(mark);
        if (on) { p.setPen(Qt::NoPen); p.setBrush(t.accent); p.drawEllipse(mark.adjusted(4.5, 4.5, -4.5, -4.5)); }
    } else p.drawPixmap(QRect(16, 14, 28, 28), launcher::icon(QString::fromStdString(icon_), isEnabled() ? t.accent_text : t.muted).pixmap(QSize(28, 28), devicePixelRatioF()));
    QFont bold = font();
    bold.setWeight(QFont::Bold);
    p.setFont(bold);
    p.setPen(isEnabled() ? t.text : t.muted);
    p.drawText(QRect(58, 11, width() - 70, 22), Qt::AlignLeft | Qt::AlignVCenter, text());
    p.setFont(font());
    p.setPen(t.muted);
    p.drawText(QRect(58, 34, width() - 70, height() - 38), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, description_);
}

TileGrid::TileGrid(std::vector<Tile*> tiles, int most_columns) : layout_(new QGridLayout(this)), tiles_(std::move(tiles)), most_(most_columns) {
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(10);
    for (size_t i = 0; i < tiles_.size(); ++i) layout_->addWidget(tiles_[i], int(i), 0);
}
void TileGrid::resizeEvent(QResizeEvent* e) {
    const int width = e->size().width(), columns = std::clamp(width / 280, 1, most_);
    if (columns != columns_) {
        columns_ = columns;
        for (size_t i = 0; i < tiles_.size(); ++i) layout_->addWidget(tiles_[i], int(i) / columns, int(i) % columns);
        for (int c = 0; c < most_; ++c) layout_->setColumnStretch(c, c < columns);
    }
    int height = 0;
    for (const auto* tile : tiles_) height = std::max(height, tile->height_at((width - (columns - 1) * layout_->spacing()) / columns));
    for (auto* tile : tiles_) tile->setFixedHeight(height);
}

ResourceList::ResourceList(QWidget* parent) : QWidget(parent) {
    auto* grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(5);
    grid->setColumnStretch(2, 1);
}
void ResourceList::show_resources(const std::vector<installer::MissingResource>& missing, installer::Program program, bool only_missing) {
    auto* grid = static_cast<QGridLayout*>(layout());
    while (auto* item = grid->takeAt(0)) { delete item->widget(); delete item; }
    using enum installer::Resource;
    int row = 0;
    const auto add = [&](Tone tone, const QString& name, const QString& state) {
        auto* mark = new QLabel;
        mark->setPixmap(icon(tone == Tone::Good ? "check" : "warning", tone_color(tone)).pixmap(QSize(20, 20), devicePixelRatioF()));
        grid->addWidget(mark, row, 0, Qt::AlignTop);
        grid->addWidget(new QLabel(name), row, 1, Qt::AlignTop);
        grid->addWidget(text_label(state, "muted"), row++, 2);
    };
    QStringList there;
    for (const auto r : {Program, GameData, Levels, Audio, Movies, Manual}) {
        const auto found = std::ranges::find(missing, r, &installer::MissingResource::resource);
        if (found != missing.end()) add(found->required ? Tone::Bad : Tone::Warn, resource_name(r), missing_text(*found));
        else if (r == Program && program == installer::Program::Foreign) add(Tone::Bad, resource_name(r), QObject::tr("There, but it cannot be started here"));
        else there << resource_name(r);
    }
    if (!only_missing && !there.isEmpty()) add(Tone::Good, QObject::tr("Complete"), there.join(", "));
    setVisible(row > 0);
}

QColor tone_color(Tone tone) {
    switch (tone) {
    case Tone::Good: return theme().good;
    case Tone::Warn: return theme().warn;
    case Tone::Bad: return theme().bad;
    case Tone::Info: break;
    }
    return theme().focus;
}

Banner::Banner(QWidget* parent) : QFrame(parent), icon_(new QLabel), text_(new QLabel) {
    setObjectName("banner");
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(14, 11, 14, 11);
    row->setSpacing(12);
    icon_->setFixedSize(24, 24);
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::RichText);
    text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->addWidget(icon_, 0, Qt::AlignTop);
    row->addWidget(text_, 1);
    hide();
}
void Banner::show_message(Tone tone, const QString& headline, const QString& detail) {
    const QColor color = tone_color(tone);
    setStyleSheet(QString("QFrame#banner { background: %1; border: 1px solid %2; border-left: 5px solid %2; border-radius: 8px; }").arg(theme().raised.name(), color.name()));
    icon_->setPixmap(icon(tone == Tone::Good ? "check" : tone == Tone::Info ? "info" : "warning", color).pixmap(QSize(24, 24), devicePixelRatioF()));
    text_->setText("<b>" + headline.toHtmlEscaped() + "</b>" + (detail.isEmpty() ? QString() : "<br>" + detail.toHtmlEscaped().replace('\n', "<br>")));
    text_->setAccessibleName(headline + ". " + detail);
    show();
    // The button that caused the message may be further down the page; wait for the new layout, then scroll up to it.
    QTimer::singleShot(0, this, [this] {
        for (auto* p = parentWidget(); p; p = p->parentWidget())
            if (auto* area = qobject_cast<QScrollArea*>(p)) { area->ensureWidgetVisible(this, 0, 20); break; }
    });
    QAccessibleEvent event(this, QAccessible::Alert);
    QAccessible::updateAccessibility(&event);
}
void Banner::clear() { hide(); }

void fit_height(QAbstractScrollArea* view, int rows, int row_height, int header, int most) { view->setFixedHeight(header + std::clamp(rows, 1, most) * row_height + 8); }

Card::Card(const QString& title, QWidget* parent) : QFrame(parent), body(new QVBoxLayout(this)) {
    setObjectName("card");
    body->setContentsMargins(18, 14, 18, 14);
    body->setSpacing(10);
    if (!title.isEmpty()) body->addWidget(text_label(title, "section"));
}
void Card::add_row(const QString& title, const QString& description, QWidget* control) {
    if (!first_row_) {
        auto* line = new QFrame;
        line->setObjectName("line");
        body->addWidget(line);
    }
    first_row_ = false;
    auto* row = new QHBoxLayout;
    row->setSpacing(18);
    auto* words = new QVBoxLayout;
    words->setSpacing(2);
    auto* name = text_label(title, "rowtitle");
    words->addWidget(name);
    if (!description.isEmpty()) words->addWidget(text_label(description, "muted"));
    row->addLayout(words, 1);
    if (control) {
        if (auto* segmented = dynamic_cast<Segmented*>(control)) segmented->set_accessible_name(title);
        else control->setAccessibleName(title);
        control->setAccessibleDescription(description);
        name->setBuddy(control);
        row->addWidget(control, 0, Qt::AlignVCenter | Qt::AlignRight);
    }
    body->addLayout(row);
}

Page::Page(const QString& title, const QString& subtitle, QWidget* parent) : QScrollArea(parent) {
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    auto* content = new QWidget;
    content->setObjectName("page");
    outer_ = new QVBoxLayout(content);
    body = new QVBoxLayout;
    body->setSpacing(16);
    outer_->addLayout(body);
    outer_->addStretch(1);
    if (!title.isEmpty()) {
        auto* head = new QVBoxLayout;
        head->setSpacing(3);
        head->addWidget(text_label(title, "title"));
        if (!subtitle.isEmpty()) head->addWidget(text_label(subtitle, "muted"));
        body->addLayout(head);
    }
    setWidget(content);
}
void Page::resizeEvent(QResizeEvent* e) {
    const int side = std::max(e->size().width() < 700 ? 16 : 28, (e->size().width() - 1080) / 2);
    outer_->setContentsMargins(side, 20, side, 24);
    QScrollArea::resizeEvent(e);
}

QLabel* text_label(const QString& text, const char* style) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    if (style) label->setObjectName(style);
    return label;
}
QPushButton* button(const QString& text, const char* icon_name, bool primary) {
    auto* b = new QPushButton(text);
    if (icon_name) { b->setIcon(icon(icon_name, primary ? theme().on_accent : theme().text)); b->setIconSize({20, 20}); }
    b->setProperty("primary", primary);
    b->setAutoDefault(true); // Enter activates the focused button
    return b;
}
QLayout* button_row(std::initializer_list<QWidget*> buttons) {
    auto* row = new FlowLayout;
    for (auto* b : buttons) row->addWidget(b);
    return row;
}
void repolish(QWidget* w) { w->style()->unpolish(w); w->style()->polish(w); }

QString human_size(uint64_t bytes) { return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeTraditionalFormat); }

void show_problem(QWidget* parent, const QString& headline, const QString& detail, const std::filesystem::path& log_folder) {
    auto* box = new QMessageBox(QMessageBox::Warning, headline, headline, QMessageBox::NoButton, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName("problem");
    box->setInformativeText(detail);
    box->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (!log_folder.empty()) {
        auto* open = box->addButton(QObject::tr("Open log folder"), QMessageBox::ActionRole);
        QObject::connect(open, &QAbstractButton::clicked, box, [log_folder] { open_folder(log_folder); });
    }
    box->setDefaultButton(box->addButton(QObject::tr("Close"), QMessageBox::RejectRole));
    box->open();
}
void ask(QWidget* parent, const QString& question, const QString& detail, const QString& yes, std::function<void()> on_yes) {
    auto* box = new QMessageBox(QMessageBox::Question, question, question, QMessageBox::NoButton, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName("question");
    box->setInformativeText(detail);
    auto* accept = box->addButton(yes, QMessageBox::AcceptRole);
    box->setDefaultButton(box->addButton(QObject::tr("Cancel"), QMessageBox::RejectRole));
    QObject::connect(accept, &QAbstractButton::clicked, parent, std::move(on_yes));
    box->open();
}
void open_folder(const std::filesystem::path& folder) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(folder.native())));
}
} // namespace xmn::launcher
