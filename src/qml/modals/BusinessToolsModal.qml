pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: root
    anchors.fill: parent

    property string pendingLimitTitle: ""
    property string pendingLimitMessage: ""
    property string pendingDeleteCatalogId: ""
    property string pendingDeleteProductCatId: ""
    property string pendingDeleteProductId: ""
    property real pendingDeleteAutoReplyId: 0


    function openLimitDialog(title: string, message: string): void {
        root.pendingLimitTitle = title;
        root.pendingLimitMessage = message;
        catalogLimitLazy.open();
    }
    function openDeleteCatalog(targetId: string): void {
        root.pendingDeleteCatalogId = targetId;
        deleteCatalogLazy.open();
    }
    function openDeleteProduct(catId: string, productId: string): void {
        root.pendingDeleteProductCatId = catId;
        root.pendingDeleteProductId = productId;
        deleteProductLazy.open();
    }
    function openDeleteProducts(): void {
        deleteProductsLazy.open();
    }
    function openDeleteAutoReply(targetId: real): void {
        root.pendingDeleteAutoReplyId = targetId;
        deleteAutoReplyLazy.open();
    }

    LazyPopup {
        id: catalogLimitLazy
        destroyOnClose: true
        ZConfirmDialog {
            showCancel: false
            title: root.pendingLimitTitle
            okText: I18n.t("Đóng", "Close")
            ZText {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.pendingLimitMessage
            }
        }
    }
    Connections {
        target: ZaloClient.business
        function onLimitReached(title: string, message: string): void {
            root.openLimitDialog(title, message);
        }
    }
    ZFilePicker {
        id: productPhotoPicker
        title: I18n.t("Chọn ảnh sản phẩm", "Choose product photo")
        fileMode: ZFilePicker.OpenFile
        nameFilters: [I18n.t("Hình ảnh (*.png *.jpg *.jpeg *.gif)", "Images (*.png *.jpg *.jpeg *.gif)")]
        onAccepted: ZaloClient.business.addProductPhoto(TextUtils.urlText(selectedFile))
    }
    LazyPopup {
        id: deleteCatalogLazy
        destroyOnClose: true
        ZConfirmDialog {
            danger: true
            title: I18n.t("Xóa danh mục này?", "Delete this catalog?")
            message: I18n.t("Danh mục và toàn bộ sản phẩm trong đó sẽ bị xóa. Thao tác này không hoàn tác được.", "The catalog and all its products will be deleted. This cannot be undone.")
            okText: I18n.t("Xóa", "Delete")
            onAccepted: ZaloClient.business.deleteCatalog(root.pendingDeleteCatalogId)
        }
    }
    LazyPopup {
        id: deleteProductLazy
        destroyOnClose: true
        ZConfirmDialog {
            danger: true
            title: I18n.t("Xóa sản phẩm này?", "Delete this product?")
            message: I18n.t("Sản phẩm sẽ bị xóa khỏi danh mục. Thao tác này không hoàn tác được.", "The product will be removed from the catalog. This cannot be undone.")
            okText: I18n.t("Xóa", "Delete")
            onAccepted: ZaloClient.business.deleteProduct(root.pendingDeleteProductCatId, root.pendingDeleteProductId)
        }
    }
    LazyPopup {
        id: deleteProductsLazy
        destroyOnClose: true
        ZConfirmDialog {
            danger: true
            title: I18n.t("Xóa %1 sản phẩm?", "Delete %1 products?").arg(ZaloClient.business.selectedProductCount)
            message: I18n.t("Các sản phẩm đã chọn sẽ bị xóa khỏi danh mục. Thao tác này không hoàn tác được.", "The selected products will be removed from the catalog. This cannot be undone.")
            okText: I18n.t("Xóa", "Delete")
            onAccepted: ZaloClient.business.deleteSelectedProducts()
        }
    }
    LazyPopup {
        id: deleteAutoReplyLazy
        destroyOnClose: true
        ZConfirmDialog {
            danger: true
            title: I18n.t("Xóa tin trả lời tự động này?", "Delete this auto-reply?")
            message: I18n.t("Quy tắc trả lời tự động sẽ bị xóa. Thao tác này không hoàn tác được.", "The auto-reply rule will be deleted. This cannot be undone.")
            okText: I18n.t("Xóa", "Delete")
            onAccepted: ZaloClient.business.deleteAutoReply(root.pendingDeleteAutoReplyId)
        }
    }

    function close(): void {
        ZaloClient.ui.closeBusinessTools();
    }

    ZModalScrim {
        onDismissed: root.close()
    }

    ZModalCard {
        id: card
        width: Math.min(root.width - Theme.dp(32), Theme.dp(660))
        height: Math.min(root.height - Theme.dp(40), Theme.dp(620))
        showHeader: false
        contentMargins: 0
        contentSpacing: 0
        clip: true

        Rectangle {
            id: tabBarTop
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(54)
            color: "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.dp(16)
                anchors.rightMargin: Theme.dp(12)
                spacing: Theme.dp(10)

                Rectangle {
                    width: Theme.dp(32)
                    height: Theme.dp(32)
                    radius: width / 2
                    color: ThemeManager.accentTonalColor
                    ZIcon {
                        anchors.centerIn: parent
                        name: "biz_tools"
                        size: 18
                        color: ThemeManager.accentTonalTextColor
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: I18n.t("Công cụ zBusiness", "zBusiness Tools")
                        font.pixelSize: Theme.fontSubtitle
                        font.weight: Font.DemiBold
                    }
                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: ZaloClient.business.loading
                              ? I18n.t("Đang đồng bộ dữ liệu zBusiness…", "Syncing zBusiness data…")
                              : I18n.t("Hồ sơ kinh doanh, danh mục sản phẩm và tin nhắn tự động",
                                       "Business profile, product catalog and auto reply")
                        font.pixelSize: Theme.fontCaption
                        color: ThemeManager.secondaryTextColor
                    }
                }

                ZIconButton {
                    width: Theme.dp(28)
                    height: Theme.dp(28)
                    iconName: "close"
                    iconSize: 16
                    iconColor: ThemeManager.secondaryTextColor
                    tooltip: I18n.t("Đóng", "Close")
                    onClicked: root.close()
                }
            }
        }

        Rectangle {
            id: tabBarBottom
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(42)
            color: "transparent"

            Rectangle {
                antialiasing: true
                anchors.bottom: tabBarBottom.bottom
                width: tabBarBottom.width
                height: 1
                color: ThemeManager.borderColor
            }

            Flickable {
                id: tabFlick
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 8
                contentWidth: tabRowStrip.width
                contentHeight: height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                interactive: contentWidth > width

                function revealItem(item: Item): void {
                    if (contentWidth <= width) return;
                    const left = item.x;
                    const right = item.x + item.width;
                    if (left < contentX) contentX = left;
                    else if (right > contentX + width) contentX = Math.min(contentWidth - width, right - width);
                }

                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(event: WheelEvent): void {
                        const limit = Math.max(0, tabFlick.contentWidth - tabFlick.width);
                        if (limit <= 0) return;
                        tabFlick.contentX = Math.max(0, Math.min(limit, tabFlick.contentX - event.angleDelta.x - event.angleDelta.y));
                    }
                }

                Row {
                    id: tabRowStrip
                    height: tabFlick.height
                    spacing: 12

                    ListModel {
                        id: tabsModel
                        ListElement { tabKey: "profile"; tabVi: "Hồ sơ kinh doanh"; tabEn: "Profile"; tabIcon: "biz_tools" }
                        ListElement { tabKey: "catalog"; tabVi: "Danh mục sản phẩm"; tabEn: "Catalog"; tabIcon: "catalog" }
                        ListElement { tabKey: "autoreply"; tabVi: "Trả lời tự động"; tabEn: "Auto Reply"; tabIcon: "autoreply" }
                        ListElement { tabKey: "package"; tabVi: "Gói zBusiness"; tabEn: "Package"; tabIcon: "briefcase" }
                    }
                    Repeater {
                        model: tabsModel

                        Rectangle {
                            id: tabBtn
                            required property string tabKey
                            required property string tabVi
                            required property string tabEn
                            required property string tabIcon
                            readonly property bool selected: ZaloClient.business.tab === tabBtn.tabKey

                            anchors.verticalCenter: tabRowStrip.verticalCenter
                            height: Theme.dp(30)
                            width: tabInner.implicitWidth + Theme.dp(20)
                            radius: height / 2
                            onSelectedChanged: if (tabBtn.selected) tabFlick.revealItem(tabBtn)
                            color: tabBtn.selected
                                   ? ThemeManager.accentTonalColor
                                   : (tabBtnMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor)

                            RowLayout {
                                id: tabInner
                                anchors.centerIn: parent
                                spacing: 6
                                ZIcon {
                                    name: tabBtn.tabIcon
                                    size: 14
                                    color: tabBtn.selected ? ThemeManager.accentTonalTextColor : ThemeManager.secondaryTextColor
                                }
                                ZText {
                                    text: I18n.t(tabBtn.tabVi, tabBtn.tabEn)
                                    font.pixelSize: Theme.fontSmall
                                    font.weight: tabBtn.selected ? Font.DemiBold : Font.Normal
                                    color: tabBtn.selected ? ThemeManager.accentTonalTextColor
                                                           : ThemeManager.secondaryTextColor
                                }
                            }

                            MouseArea {
                                id: tabBtnMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: ZaloClient.business.tab = tabBtn.tabKey
                            }
                        }
                    }
                }
            }
        }

        Loader {
            id: bizTabLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: ZaloClient.business.tab === "catalog" ? catalogTabComp
                           : ZaloClient.business.tab === "autoreply" ? autoReplyTabComp
                           : ZaloClient.business.tab === "package" ? packageTabComp
                           : profileTabComp
        }
        Component { id: profileTabComp; BusinessToolsProfileTab {} }
        Component {
            id: catalogTabComp
            BusinessToolsCatalogTab {
                onDeleteCatalogRequested: function(catId: string): void {
                    root.openDeleteCatalog(catId);
                }
                onDeleteProductRequested: function(catId: string, productId: string): void {
                    root.openDeleteProduct(catId, productId);
                }
                onDeleteProductsRequested: root.openDeleteProducts()
                onPhotoPickRequested: productPhotoPicker.open()
            }
        }
        Component {
            id: autoReplyTabComp
            BusinessToolsAutoReplyTab {
                onDeleteRuleRequested: function(ruleId: real): void {
                    root.openDeleteAutoReply(ruleId);
                }
            }
        }
        Component { id: packageTabComp; BusinessToolsPackageTab {} }
    }
}
