#include "inspector_drawer.h"
#include "workspace_icons.h"
#include <QLabel>
#include <QToolTip>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

namespace cel {
QSize DrawerPages::minimumSizeHint() const {
    auto *page=currentWidget();
    return page ? page->minimumSizeHint().expandedTo(page->minimumSize()) : QSize(0,0);
}

int DrawerPages::heightForWidth(int width) const {
    auto *page=currentWidget();
    return page && page->hasHeightForWidth() ? page->heightForWidth(width) : minimumSizeHint().height();
}

InspectorDrawer::InspectorDrawer(QWidget *parent) : QFrame(parent) {
    setObjectName("inspectorDrawer");
    setStyleSheet(ui::style(R"(
        #inspectorDrawer{background:@panel;border:1px solid @line;}
        #drawerBar{background:@bar;border-bottom:1px solid @line;}
        #drawerTitle{font-size:13px;font-weight:600;}
        QScrollArea#drawerScroll{border:0;}
        QScrollBar:vertical{width:7px;background:@well;}
        QScrollBar::handle:vertical{background:@hover;border-radius:3px;min-height:24px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
    )"));
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(0,0,0,0);
    body->setSpacing(0);
    auto *bar=new QWidget;
    bar->setObjectName("drawerBar");
    bar->setAttribute(Qt::WA_StyledBackground);
    auto *head=new QHBoxLayout(bar);
    head->setContentsMargins(12,4,5,4);
    head->setSpacing(3);
    title=new QLabel;
    title->setObjectName("drawerTitle");
    head->addWidget(title,1);
    auto icon=[&](QString name,Glyph glyph,QString hint) {
        auto *b=new QPushButton;
        b->setObjectName(name);
        iconButton(b,glyph,hint,26);
        head->addWidget(b);
        return b;
    };
    pin=icon("drawerPin",Glyph::Pin,"Pin beside the canvas to keep the artwork in view");
    pin->setCheckable(true);
    connect(pin,&QPushButton::clicked,this,[this]{
        pin->setToolTip(pinned() ? "Unpin and float over the canvas" :
                                   "Pin beside the canvas to keep the artwork in view");
        if (pinChanged) pinChanged();
    });
    auto *close=icon("drawerClose",Glyph::Close,"Close drawer");
    connect(close,&QPushButton::clicked,this,[this]{
        if (auto *button=dismiss.value(pages->currentWidget())) button->click();
        else if (closeRequested) closeRequested();
    });
    body->addWidget(bar);
    target=new QPushButton;
    target->setObjectName("drawerTarget");
    target->setFixedHeight(26);
    target->setStyleSheet(ui::style("QPushButton{text-align:left;padding:0 10px;color:@text;background:@panel;border:0;}QPushButton:hover{background:@hover;}"));
    target->hide();
    connect(target,&QPushButton::clicked,this,[this]{
        QToolTip::showText(target->mapToGlobal(QPoint(0,target->height())),target->toolTip(),target);
    });
    body->addWidget(target);
    scroll=new QScrollArea;
    scroll->setObjectName("drawerScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setFocusPolicy(Qt::NoFocus);
    pages=new DrawerPages;
    pages->setObjectName("drawerPages");
    // Do not let QStackedLayout stamp the largest child's minimum height on
    // every page. The scroll area uses the current page's hint instead.
    pages->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    // Page zero means the drawer has been dismissed.
    pages->addWidget(new QWidget);
    scroll->setWidget(pages);
    body->addWidget(scroll,1);
    connect(pages,&QStackedWidget::currentChanged,this,[this] {
        pages->updateGeometry();
        scroll->verticalScrollBar()->setValue(0);
        scroll->horizontalScrollBar()->setValue(0);
    });
    hide();
}

// Standalone panels own their close behavior (including ending an effect
// preview). In the workspace expose that action once, in the fixed header.
void InspectorDrawer::usePageClose(QWidget *page,const char *buttonId) {
    if (auto *button=page->findChild<QAbstractButton *>(buttonId)) {
        button->hide();
        dismiss.insert(page,button);
    }
}

void InspectorDrawer::setTarget(const QString &name,const QString &detail) {
    target->setText(target->fontMetrics().elidedText(name,Qt::ElideMiddle,std::max(200,width()-26)).replace("&","&&"));
    const auto text=(pinned()?QString("Pinned"):QString("Floating"))+" · "+detail;
    target->setAccessibleName(text);
    target->setToolTip(text.toHtmlEscaped().replace("\n","<br>"));
    target->show();
}
void InspectorDrawer::setTitle(const QString &name) {
    title->setText(name);
    setAccessibleName(name);
}
bool InspectorDrawer::pinned() const {return pin->isChecked();}
} // namespace cel
