pragma ComponentBehavior: Bound
import QtQuick
import Zalos

IconButtonItem {
    id: root

    property string tooltip: ""
    property int tooltipDelay: 350

    Accessible.role: Accessible.Button
    Accessible.name: root.tooltip !== "" ? root.tooltip : root.iconName
    Accessible.focusable: true
    Accessible.onPressAction: root.click()

    onHoveredChanged: {
        if (root.hovered && root.tooltip !== "") UiWindow.showTooltip(root, root.tooltip, root.tooltipDelay);
        else UiWindow.hideTooltip(root);
    }
    onTooltipChanged: {
        if (root.hovered && root.tooltip !== "") UiWindow.showTooltip(root, root.tooltip, root.tooltipDelay);
        else if (UiWindow.tooltipItem === root) UiWindow.hideTooltip(root);
    }
    Component.onDestruction: UiWindow.hideTooltip(root)
}
