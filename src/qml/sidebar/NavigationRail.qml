pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: root

    signal shortcutsRequested()
    signal logoutRequested()
    color: ThemeManager.railBackgroundColor

    readonly property string currentTab: ZaloClient.currentNavigationTab
    readonly property bool compact: width < Theme.railWidth
    property bool portraitWindow: false
    readonly property bool clickOnlyMenus: root.compact || root.portraitWindow
    readonly property int buttonSize: compact ? Theme.dp(40) : Theme.dp(48)
    readonly property int iconSize: compact ? 22 : 24
    readonly property bool foldersShown: ZaloClient.settings.showLabelFolders && ZaloClient.labelRows.count > 0
    readonly property string folderStyle: ZaloClient.settings.labelFolderStyle
    readonly property string folderBadge: ZaloClient.settings.labelFolderBadge
    readonly property bool folderShowCount: ZaloClient.settings.labelFolderShowCount

    readonly property bool accountMenuOpened: accountMenuLazy.opened
    readonly property bool snipMenuOpened: snipMenuLazy.opened
    readonly property bool bizMenuOpened: bizMenuLazy.opened

    function labelMenuPopup(): ZPopupMenu { return labelMenuLazy.ensure() as ZPopupMenu; }
    function accountMenuPopup(): ZPopupMenu { return accountMenuLazy.ensure() as ZPopupMenu; }
    function snipMenuPopup(): ZPopupMenu { return snipMenuLazy.ensure() as ZPopupMenu; }
    function bizMenuPopup(): ZPopupMenu { return bizMenuLazy.ensure() as ZPopupMenu; }
    component RailButton: ZIconButton {
        id: btn
        property bool active: false

        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.compact ? Theme.dp(40) : Theme.dp(44)
        Layout.preferredHeight: root.compact ? Theme.dp(40) : Theme.dp(44)
        activeFocusOnTab: false
        iconSize: root.iconSize
        iconColor: btn.active ? (ThemeManager.isDarkMode ? ThemeManager.railForegroundColor : ThemeManager.accentColor)
                              : (btn.hovered ? ThemeManager.railForegroundColor : ThemeManager.railIdleIconColor)
        hoverColor: btn.pressed ? ThemeManager.railButtonPressedColor : ThemeManager.railButtonHoverColor
        hoverMuted: btn.active
        fadeDuration: 140
        hoverScale: 1.05
        pressedScale: 0.93
        tooltipDelay: 400
        Accessible.role: Accessible.PageTab
        Accessible.checkable: true
        Accessible.checked: btn.active

        Rectangle {
            id: activeFill
            z: -1
            anchors.fill: btn
            radius: activeFill.width / 2
            color: btn.hovered ? ThemeManager.railActiveHoverColor : ThemeManager.railActiveButtonColor
            opacity: btn.active ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
        }
    }

    component RailBadge: ZBadge {
        id: railBadge
        required property Item button
        x: railBadge.button.width - railBadge.width - 2
        y: 2
        size: 20
        fontPixelSize: Theme.fontSmall
        scale: railBadge.count > 0 ? 1.0 : 0.0
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        borderColor: root.color
        borderWidth: 1.5
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: Theme.dp(20)
        anchors.bottomMargin: Theme.dp(12)
        spacing: Theme.dp(4)

        Item {
            id: accountAvatarBox
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.buttonSize
            Layout.preferredHeight: root.buttonSize
            Layout.bottomMargin: Theme.dp(16)

            ZAvatar {
                objectName: "railAvatar"
                anchors.centerIn: parent
                size: root.compact ? 36 : 44
                avatarUrl: ZaloClient.currentUserAvatar
                name: ZaloClient.currentUserName
                isOnline: ZaloClient.isConnected && ZaloClient.serverSettings.showOnlineStatus
                showStatusDot: true
                showOfflineDot: true
            }

            MouseArea {
                id: avatarMouse
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                hoverEnabled: true
                onClicked: {
                    if (root.clickOnlyMenus) root.accountMenuPopup().toggle();
                    else root.accountMenuPopup().open();
                }
                onContainsMouseChanged: if (containsMouse && !root.clickOnlyMenus) root.accountMenuPopup().open()
            }
            ZLazyTip {
                host: accountAvatarBox
                shown: avatarMouse.containsMouse && !root.accountMenuOpened && ZaloClient.currentUserName !== ""
                openDelay: 400
                text: ZaloClient.currentUserName
            }
        }

        RailButton {
            id: messagesButton
            iconName: "chat"
            tooltip: I18n.t("Tin nhắn", "Messages")
            active: root.currentTab === "messages" && (!root.foldersShown || ZaloClient.conversationModel.labelFilter === 0)
                    && !(ZaloClient.currentConversationId !== "" && ZaloClient.currentConversationId === ZaloClient.myCloudId)
            onClicked: {
                ZaloClient.openMessagesTab();
                if (root.foldersShown) ZaloClient.conversationModel.setLabelFilter(0);
            }
            RailBadge { button: messagesButton; count: ZaloClient.conversationModel.totalUnreadCount }
        }

        RailButton {
            iconName: "my_docs"
            tooltip: I18n.t("Tài liệu của tôi", "My Documents")
            active: root.currentTab === "cloud" || (root.currentTab === "messages" && ZaloClient.currentConversationId !== "" && ZaloClient.currentConversationId === ZaloClient.myCloudId)
            onClicked: {
                ZaloClient.openMyCloud();
            }
        }

        RailButton {
            id: contactsButton
            objectName: "contactsRailButton"
            iconName: "contacts"
            tooltip: I18n.t("Danh bạ", "Contacts")
            active: root.currentTab === "contacts"
            onClicked: {
                ZaloClient.setCurrentNavigationTab("contacts");
                if (ZaloClient.contactModel.activeCategory === "") {
                    ZaloClient.contactModel.setCategoryFilter("friends");
                }
            }
            RailBadge { button: contactsButton; count: ZaloClient.friendRequests.unreadCount }
        }

        RailButton {
            id: snipButton
            iconName: "screenshot"
            tooltip: I18n.t("Chụp màn hình", "Capture screenshot") + (ZaloClient.screenshotShortcut.count > 0 ? " (" + ZaloClient.screenshotShortcut.primary + ")" : "")
            active: root.snipMenuOpened
            onHoveredChanged: if (snipButton.hovered && !root.clickOnlyMenus) root.snipMenuPopup().open()
            onClicked: {
                if (root.clickOnlyMenus) root.snipMenuPopup().toggle();
                else root.snipMenuPopup().open();
            }
        }

        ZMenuDivider { color: ThemeManager.railDividerColor; visible: root.foldersShown; Layout.leftMargin: Theme.dp(10); Layout.rightMargin: Theme.dp(10); Layout.topMargin: Theme.dp(4); Layout.bottomMargin: Theme.dp(4) }

        Flickable {
            id: folderFlick
            visible: root.foldersShown
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: folderColumn.implicitHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: 6000
            maximumFlickVelocity: 2500
            ZScroll.vertical: ZScrollBar {
                id: folderScroll
                policy: ZScroll.AsNeeded
            }

            ColumnLayout {
                id: folderColumn
                y: 4
                width: folderFlick.contentWidth
                spacing: 4
                Repeater {
                    model: root.foldersShown ? ZaloClient.labelRows.rows : null
                    LabelFolderItem {
                        id: labelFolderItem
                        objectName: "labelFolderItem"
                        required property LabelView modelData
                        Layout.alignment: Qt.AlignHCenter
                        size: root.compact ? 40 : 44
                        style: root.folderStyle
                        badge: root.folderBadge
                        dotColor: labelFolderItem.modelData.dotColor
                        initials: labelFolderItem.modelData.initials
                        count: root.folderShowCount ? labelFolderItem.modelData.count : 0
                        active: ZaloClient.currentNavigationTab === "messages" && ZaloClient.conversationModel.labelFilter === labelFolderItem.modelData.id
                        onMenuRequested: root.openLabelMenu(labelFolderItem, labelFolderItem.modelData)
                        onClicked: {
                            const next = labelFolderItem.active ? 0 : labelFolderItem.modelData.id;
                            ZaloClient.setCurrentNavigationTab("messages");
                            ZaloClient.conversationModel.setLabelFilter(next);
                        }
                    }
                }
            }
        }

        Item { visible: !root.foldersShown; Layout.fillHeight: true }

        RailButton {
            visible: ZaloClient.settings.showKikiButton
            iconName: "kiki"
            tooltip: I18n.t("Trợ lý Kiki", "Kiki Assistant")
            active: root.currentTab === "kiki"
            onClicked: {
                ZaloClient.setCurrentNavigationTab("kiki");
            }
        }

        RailButton {
            id: bizButton
            visible: ZaloClient.settings.showBusinessButton
            iconName: "biz_tools"
            tooltip: I18n.t("Công cụ zBusiness", "zBusiness Tools")
            active: root.bizMenuOpened
            onHoveredChanged: if (bizButton.hovered && !root.clickOnlyMenus) root.bizMenuPopup().open()
            onClicked: {
                if (root.clickOnlyMenus) root.bizMenuPopup().toggle();
                else root.bizMenuPopup().open();
            }
        }
    }

    property int labelMenuLabelId: 0
    property string labelMenuLabelName: ""
    property color labelMenuDotColor: "transparent"
    property real labelMenuTop: 0

    function openLabelMenu(source: Item, row: LabelView): void {
        root.labelMenuLabelId = row.id;
        root.labelMenuLabelName = row.text;
        root.labelMenuDotColor = row.dotColor;
        root.labelMenuTop = PopupPlacement.mapY(source, root, 0, 0);
        const menu = root.labelMenuPopup();
        if (!menu.opened) menu.open();
    }

    LazyPopup {
        id: labelMenuLazy
        destroyOnClose: true
        ZPopupMenu {
            id: labelMenu
            objectName: "labelFolderMenu"
            x: root.width + Theme.dp(6)
            sideOffset: root.width + Theme.dp(6)
            y: Math.max(Theme.dp(12), Math.min(root.height - height - Theme.dp(12), root.labelMenuTop - Theme.dp(6)))

            contentItem: ColumnLayout {
                spacing: Theme.dp(2)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.dp(10)
                    Layout.rightMargin: Theme.dp(10)
                    Layout.topMargin: Theme.dp(4)
                    Layout.bottomMargin: Theme.dp(4)
                    spacing: Theme.dp(8)

                    Rectangle {
                        Layout.preferredWidth: Theme.dp(12)
                        Layout.preferredHeight: Theme.dp(12)
                        radius: width / 2
                        color: root.labelMenuDotColor
                    }

                    ZText {
                        Layout.fillWidth: true
                        text: root.labelMenuLabelName
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                }

                ZMenuDivider {}

                ZMenuRow {
                    objectName: "labelMenuEdit"
                    icon: "edit"
                    label: I18n.t("Sửa", "Edit")
                    onTriggered: {
                        labelMenu.close();
                        ZaloClient.ui.setLabelMembers(root.labelMenuLabelId);
                    }
                }

                ZMenuRow {
                    objectName: "labelMenuMarkRead"
                    icon: "check"
                    label: I18n.t("Đánh dấu đã đọc", "Mark as read")
                    onTriggered: {
                        labelMenu.close();
                        ZaloClient.conversationActions.markLabelConversationsRead(root.labelMenuLabelId);
                    }
                }

                ZMenuRow {
                    objectName: "labelMenuRemove"
                    icon: "trash"
                    danger: true
                    label: I18n.t("Xóa thẻ", "Remove label")
                    onTriggered: {
                        labelMenu.close();
                        labelRemoveConfirmLazy.open();
                    }
                }
            }
        }
    }

    LazyPopup {
        id: labelRemoveConfirmLazy
        destroyOnClose: true
        ZConfirmDialog {
            id: labelRemoveConfirm
            objectName: "labelRemoveConfirm"
            maxWidth: 340
            danger: true
            title: I18n.t("Xóa thẻ phân loại?", "Remove label?")
            message: I18n.t("Thẻ “%1” sẽ bị gỡ khỏi mọi hội thoại trên tất cả thiết bị.",
                            "“%1” is removed from every conversation on all devices.").arg(root.labelMenuLabelName)
            okText: I18n.t("Xóa", "Remove")
            onAccepted: ZaloClient.labels.remove(root.labelMenuLabelId)
        }
    }

    LazyPopup {
        id: accountMenuLazy
        destroyOnClose: true
        ZHoverMenu {
            id: accountMenu
            objectName: "accountMenu"
            triggerHovered: avatarMouse.containsMouse
            closeOnLeave: !root.clickOnlyMenus
            x: root.width + Theme.dp(6)
            sideOffset: root.width + Theme.dp(6)
            y: Theme.dp(12)

            ZMenuRow {
                id: accountProfileRow
                objectName: "accountMenuProfile"
                icon: "user"
                label: ZaloClient.currentUserName !== "" ? ZaloClient.currentUserName : I18n.t("Hồ sơ của bạn", "Profile")
                onTriggered: { accountMenu.close(); ZaloClient.viewProfile(ZaloClient.myUid); }

                ZAvatar {
                    objectName: "accountMenuAvatar"
                    anchors.verticalCenter: accountProfileRow.verticalCenter
                    x: Theme.dp(8)
                    size: 20
                    avatarUrl: ZaloClient.currentUserAvatar
                    name: ZaloClient.currentUserName
                }
            }
            ZMenuDivider { objectName: "accountMenuDivider" }
            ZMenuRow {
                icon: "settings"
                label: I18n.t("Cài đặt", "Settings")
                onTriggered: { accountMenu.close(); ZaloClient.openSettings("general"); }
            }
            ZMenuRow {
                objectName: "accountMenuShortcuts"
                icon: "keyboard"
                label: I18n.t("Phím tắt", "Keyboard shortcuts")
                onTriggered: { accountMenu.close(); root.shortcutsRequested(); }
            }
            ZMenuRow {
                objectName: "accountMenuReport"
                icon: "help"
                label: I18n.t("Báo lỗi", "Report issue")
                onTriggered: { accountMenu.close(); ZaloClient.links.openExternalUrl("https://github.com/duynguyenvp/zalos/issues"); }
            }
            ZMenuRow {
                objectName: "accountMenuLogout"
                icon: "logout"
                label: I18n.t("Đăng xuất", "Log out")
                danger: true
                onTriggered: { accountMenu.close(); root.logoutRequested(); }
            }
        }
    }

    LazyPopup {
        id: snipMenuLazy
        destroyOnClose: true
        ZHoverMenu {
            id: snipMenu
            objectName: "snipMenu"
            triggerHovered: snipButton.hovered
            closeOnLeave: !root.clickOnlyMenus
            x: root.width + Theme.dp(6)
            sideOffset: root.width + Theme.dp(6)
            y: Math.min(root.height - height - Theme.dp(12), Math.max(Theme.dp(12), snipButton.y))

            ZMenuRow {
                icon: "screenshot"
                label: I18n.t("Chụp cửa sổ Zalos", "Capture Zalos window")
                shortcut: ZaloClient.shortcuts.primaryText("app.screenshotWindow")
                onTriggered: {
                    snipMenu.close();
                    ZaloClient.screenshot.captureZalosWindow();
                }
            }

            ZMenuRow {
                icon: "chat"
                enabled: ZaloClient.currentNavigationTab === "messages" && ZaloClient.currentConversationId !== ""
                label: I18n.t("Chụp khung trò chuyện", "Capture chat area")
                onTriggered: {
                    snipMenu.close();
                    ZaloClient.screenshot.captureChatArea();
                }
            }

            ZMenuRow {
                icon: "crop"
                label: I18n.t("Chụp màn hình kèm Zalos", "Capture screen with Zalos")
                onTriggered: {
                    snipMenu.close();
                    ZaloClient.screenshot.captureRegion(false);
                }
            }

            ZMenuRow {
                icon: "crop"
                label: I18n.t("Chụp màn hình ẩn Zalos", "Capture screen hiding Zalos")
                onTriggered: {
                    snipMenu.close();
                    ZaloClient.screenshot.captureRegion(true);
                }
            }

            ZMenuDivider {}

            ZMenuRow {
                objectName: "snipDelayRow"
                icon: "timer"
                label: ZaloClient.screenshot.captureDelaySeconds === 3
                       ? I18n.t("Độ trễ: 3 giây", "Delay: 3 seconds")
                       : (ZaloClient.screenshot.captureDelaySeconds === 5
                          ? I18n.t("Độ trễ: 5 giây", "Delay: 5 seconds")
                          : I18n.t("Độ trễ: chụp ngay", "Delay: immediately"))
                onTriggered: ZaloClient.screenshot.captureDelaySeconds = ZaloClient.screenshot.captureDelaySeconds === 0
                             ? 3
                             : (ZaloClient.screenshot.captureDelaySeconds === 3 ? 5 : 0)
            }
        }
    }

    LazyPopup {
        id: bizMenuLazy
        destroyOnClose: true
        ZHoverMenu {
            id: bizMenu
            objectName: "bizMenu"
            triggerHovered: bizButton.hovered
            closeOnLeave: !root.clickOnlyMenus
            x: root.width + Theme.dp(6)
            sideOffset: root.width + Theme.dp(6)
            y: Math.min(root.height - height - Theme.dp(12), Math.max(Theme.dp(12), bizButton.y - height / 2))

            ZMenuHeader {
                text: I18n.t("Công cụ zBusiness", "zBusiness Tools")
            }

            ZMenuDivider {}

            ZMenuRow {
                icon: "biz_tools"
                label: I18n.t("Hồ sơ & Công cụ kinh doanh", "Business Profile & Tools")
                onTriggered: {
                    bizMenu.close();
                    ZaloClient.business.open();
                }
            }

            ZMenuRow {
                icon: "catalog"
                label: I18n.t("Danh mục sản phẩm", "Product Catalog")
                onTriggered: {
                    bizMenu.close();
                    ZaloClient.business.openCatalog();
                }
            }

            ZMenuRow {
                icon: "autoreply"
                label: I18n.t("Trả lời tự động", "Auto reply")
                onTriggered: {
                    bizMenu.close();
                    ZaloClient.business.openAutoReply();
                }
            }

            ZMenuRow {
                icon: "briefcase"
                label: I18n.t("Quản lý gói zBusiness", "Manage zBusiness Package")
                onTriggered: {
                    bizMenu.close();
                    ZaloClient.business.openPackage();
                }
            }
        }
    }
}
