#pragma once

class QWidget;

namespace cel {
struct Session;
bool recordDialog(QWidget *parent, Session &session);
}
