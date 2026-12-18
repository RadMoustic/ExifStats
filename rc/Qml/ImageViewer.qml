import QtQuick
import QtQuick.Controls
import QtQuick.Layouts 
import QtQuick.Window

import ExifStats

Rectangle
{
	id: imageViewerRoot
	clip: true
	color: "black"

	property alias imageViewerChild: imageTexture
	property real initialScale: 1.0
	property real maxZoom: Math.max(15, Math.max(imageTexture.mImageWidth, imageTexture.mImageHeight) / 250)
	property bool quitFullScreenOnClose: true
	
	function resetView()
	{
		imageViewer.scale = 1.0
		imageViewer.x = 0
		imageViewer.y = 0
	}
	
	function closeView()
	{
		imageViewerRoot.visible = false;
		if(quitFullScreenOnClose)
		{
			MainQmlBinder.mFullScreen = false;
		}
		imageInfo.display = false;
		imageTexture.cancelAllDownloadRequests();
	}
	
	function getMinMax(pSize, pScale, pOffset)
	{
		let scaledSize = pSize * pScale;
		let scaledOrigin = (pSize - scaledSize) / 2.0;
		let scaledImageOffset = pOffset * pScale;

		let min = (scaledOrigin + scaledImageOffset >= 0) 
			? scaledOrigin 
			: (2.0 * scaledOrigin + scaledImageOffset);
			
		let max = (scaledOrigin + scaledImageOffset >= 0) 
			? scaledOrigin 
			: -scaledImageOffset;
			
		return { "min": min, "max": max };
	}
	
	Connections
	{
		target: Screen
		
		function onOrientationChanged()
		{
			resetView();
		}
	}
	
	function showUIOverlay()
	{
		uiOverlay.opacity = 1;
		hideOverlay.restart();
	}
	
	onVisibleChanged:
	{
		if(visible)
		{
			showUIOverlay();
		}
	}
	
	Timer
	{
		id: dragBlocker
		interval: 150
	}
	
	Item
	{
		id: imageViewer
		width: imageViewerRoot.width
		height: imageViewerRoot.height
		transformOrigin: Item.TopLeft

		property real viewportRatio: width / height
		property real fullScreenWidth: imageTexture.mImageRatio >= viewportRatio ? width : height * imageTexture.mImageRatio
		property real fullScreenHeight: imageTexture.mImageRatio >= viewportRatio ? width / imageTexture.mImageRatio : height
		property real imageOffsetX: (width - fullScreenWidth) / 2.0
		property real imageOffsetY: (height - fullScreenHeight) / 2.0

		ESImageViewerQuickItem
		{
			id: imageTexture
			
			x: imageViewer.imageOffsetX
			y: imageViewer.imageOffsetY
			width: imageViewer.fullScreenWidth
			height: imageViewer.fullScreenHeight
			focusPolicy: Qt.NoFocus
			
			Timer
			{
				id: loadPreviousAndNextHighResImagesTimer
				interval: 100
				repeat: false
				onTriggered:
				{
					var nextImage = imageTexture.mImagePath;
					var previousImage = imageTexture.mImagePath;
					
					for (let i = 0; i < 2; ++i)
					{
						nextImage = imageGrid.getNextImage(nextImage, 1);
						previousImage = imageGrid.getPreviousImage(previousImage, 1);
						
						imageTexture.downloadOriginalImage(nextImage, false);
						imageTexture.downloadOriginalImage(previousImage, false);
					}
				}
			}

			onMImagePathChanged:
			{
				imageViewerRoot.resetView();
				highResLoadingState.hide = false;
				loadPreviousAndNextHighResImagesTimer.restart();
			}
		}
		
		DragHandler
		{
			id: dragHandler
			enabled: !pinchArea.pinch.active && !dragBlocker.running && imageViewer.scale !== 1.0
			dragThreshold: 10/imageViewer.scale
			xAxis.minimum: getMinMax(imageViewer.width, imageViewer.scale, imageViewer.imageOffsetX).min
			xAxis.maximum: getMinMax(imageViewer.width, imageViewer.scale, imageViewer.imageOffsetX).max
			yAxis.minimum: getMinMax(imageViewer.height, imageViewer.scale, imageViewer.imageOffsetY).min
			yAxis.maximum: getMinMax(imageViewer.height, imageViewer.scale, imageViewer.imageOffsetY).max
		}
		
		WheelHandler
		{
			enabled: !MainQmlBinder.isMobile()
			property real previousX: 0
			property real previousY: 0
			onWheel: (pWheel) =>
			{	
				var newScale = Math.max(1.0, Math.min(imageViewerRoot.maxZoom, imageViewer.scale * (pWheel.angleDelta.y > 0 ? 1.1 : 0.9)));
				var zoomRatio = newScale / imageViewer.scale;
				
				let minMaxX = getMinMax(imageViewer.width, newScale, imageViewer.imageOffsetX);
				let minMaxY = getMinMax(imageViewer.height, newScale, imageViewer.imageOffsetY);

				imageViewer.x = Math.min(minMaxX.max, Math.max(minMaxX.min, newScale == 1.0 ? 0 : pWheel.x - (pWheel.x - imageViewer.x) * zoomRatio));
				imageViewer.y = Math.min(minMaxY.max, Math.max(minMaxY.min, newScale == 1.0 ? 0 : pWheel.y - (pWheel.y - imageViewer.y) * zoomRatio));
				imageViewer.scale = newScale;
			}
		}
	}

	PinchArea
	{
		id: pinchArea
		anchors.fill: parent
		
		property bool active: false
		
		onPinchStarted:
		{
			imageViewerRoot.initialScale = imageViewer.scale;
			pinchArea.active = true;
		}
		
		onPinchFinished:
		{
			pinchArea.active = false;
		}
		
		onPinchUpdated: (pPinch) =>
		{
			dragBlocker.restart();
					
			var newScale = Math.max(1.0, Math.min(imageViewerRoot.maxZoom, imageViewerRoot.initialScale * pPinch.scale));
			var zoomRatio = newScale / imageViewer.scale;
			var dx = pPinch.center.x - pPinch.previousCenter.x;
			var dy = pPinch.center.y - pPinch.previousCenter.y;
			
			let minMaxX = getMinMax(imageViewer.width, newScale, imageViewer.imageOffsetX);
			let minMaxY = getMinMax(imageViewer.height, newScale, imageViewer.imageOffsetY);

			imageViewer.x = Math.min(minMaxX.max, Math.max(minMaxX.min, newScale == 1.0 ? 0 : pPinch.center.x - (pPinch.center.x - imageViewer.x) * zoomRatio + dx));
			imageViewer.y = Math.min(minMaxY.max, Math.max(minMaxY.min, newScale == 1.0 ? 0 : pPinch.center.y - (pPinch.center.y - imageViewer.y) * zoomRatio + dy));
			imageViewer.scale = newScale;
		}
		
		MouseArea 
		{
			anchors.fill: parent
			
			enabled: true
			property int swipeThreshold: 80
			property int startX: 0
			property int startY: 0

			onPressed: (pMouse) =>
			{
				startX = pMouse.x;
				startY = pMouse.y;
			}

			onReleased: (pMouse) =>
			{
				var diffX = pMouse.x - startX;
				var diffY = pMouse.y - startY;
				
				if(imageViewer.scale === 1.0)
				{
					if (Math.abs(diffX) > swipeThreshold)
					{
						var newImage = "";
						if (diffX < 0)
						{
							newImage = imageGrid.getNextImage(imageTexture.mImagePath, 5);
						}
						else
						{
							newImage = imageGrid.getPreviousImage(imageTexture.mImagePath, 5);
						}
						if(newImage != "")
						{
							imageTexture.mImagePath = newImage;
						}
					}
					else if (Math.abs(diffY) > swipeThreshold)
					{
						if(diffY < 0)
						{
							imageInfo.display = true;
						}
					}
					else if (Math.abs(diffX) < 20 && Math.abs(diffY) < 20)
					{
						if(uiOverlay.opacity < 0.5)
						{
							showUIOverlay();
						}
						else
						{
							closeView();
						}
					}
				}
				else
				{
					showUIOverlay();
				}
			}
		}
	}
	
	Pane
	{
		id: imageInfo
		anchors.fill: parent
		anchors.margins: 30
		anchors.topMargin: Math.max(0, height-imageInfoMainLayout.implicitHeight-30)
		anchors.bottomMargin: 0
		opacity: 0
		clip: true
		visible: opacity > 0
		
		property bool display: false
		
		onDisplayChanged:
		{
			opacity = display ? 0.8 : 0;
		}
		
		Behavior on opacity
		{
			NumberAnimation
			{ 
				duration: 300 
				easing.type: Easing.InOutQuad 
			}
		}
				
		Label
		{
			width: parent.width
			text: "Path: " + imageTexture.mImagePath
			elide: Text.ElideLeft
			wrapMode: Text.NoWrap
		}
			
		ColumnLayout
		{
			id: imageInfoMainLayout
			clip: true
			Label{text: "" }
			Label {	text: "Width: " + imageTexture.mImageWidth }
			Label {	text: "Height: " + imageTexture.mImageHeight }
			Label {	text: "Ratio: " + imageTexture.mImageRatio.toFixed(2) }
			Label {	text: "Camera: " + imageTexture.mCameraModel }
			Label {	text: "Lens: " + imageTexture.mLensModel }
			Label {	text: "Date/Time: " + imageTexture.mDateTime }
			Label {	text: "Shutter Speed: " + (imageTexture.mShutterSpeedValue < 1.0 ? (1/imageTexture.mShutterSpeedValue).toFixed(0) : "1/" + imageTexture.mShutterSpeedValue) + "s" }
			Label {	text: "Aperture: " + imageTexture.mFNumber.toFixed(2) }
			Label {	text: "GeoLocation: " + imageTexture.mGeoLocation }
			Label {	text: "Focal Length: " + imageTexture.mFocalLength }
			Label {	text: "Focal Length 35mm equiv: " + imageTexture.mFocalLengthIn35mm }
			Label {	text: "Orientation: " + imageTexture.mOrientation }
			Label {	text: "ISO: " + imageTexture.mISOSpeedRatings }
		}
		
		MouseArea 
		{
			anchors.fill: parent
			onClicked: (pMouse) =>
			{
				imageInfo.display = false;
			}
		}
	}
	
	Timer
	{
		id: hideOverlay
		interval: 5000
		repeat: false
		onTriggered:
		{
			uiOverlay.opacity = 0;
		}
	}
	
	Item
	{
		id: uiOverlay
		anchors.fill: parent
		opacity: 1
		
		Behavior on opacity
		{
			NumberAnimation
			{ 
				duration: 300 
				easing.type: Easing.InOutQuad 
			}
		}
		
		ContrastedButton
		{
			id: closeButton
			text: "X"
			anchors.top: parent.top
			anchors.right: parent.right
			anchors.margins: 15
			
			onReleased:
			{
				closeView();
			}
		}
		
		ContrastedButton
		{
			id: copyButton
			text: "Copy"
			implicitWidth: 80
			anchors.bottom: parent.bottom
			anchors.right: parent.right
			anchors.margins: 15
			
			onReleased:
			{
				imageTexture.copyImageToClipboard();
			}
		}
		
		ContrastedButton
		{
			id: infoButton
			text: "i"
			anchors.bottom: copyButton.top
			anchors.right: parent.right
			anchors.margins: 15
			
			onReleased:
			{
				imageInfo.display = !imageInfo.display;
			}
		}
		
		CheckBox
		{
			id: originalResDownloadCheckbox
			checked: false
			text: "HQ"
			anchors.bottom: parent.bottom
			
			onCheckedChanged:
			{
				imageTexture.cancelAllDownloadRequests();
				imageTexture.mDownloadOriginalRes = originalResDownloadCheckbox.checked;
			}
		}
	}
	
	function isError(pStep)
	{
		return pStep >= 10 || pStep == -1;
	}
	
	function getHighResImageStepColor(pStep)
	{
		if(pStep == 0) // Started
			return "grey";
		if(pStep == 1) // Opening File
			return "green";
		if(pStep == 2) // Converting File
			return "green";
		if(pStep == 3) // Sending File
			return "green"
		if(isError(pStep))
			return "red";
			
		return "pink";
	}
	
	CircularProgressBar
	{
		id: highResLoadingState
		
		x: 5
		y: 5
		width: 20
		height: 20
		property bool hide: false
		
		visible: !hide && imageTexture.mHighResImageStep >= -1
		statusColor: getHighResImageStepColor(imageTexture.mHighResImageStep)
		loading: imageTexture.mHighResImageStep >= 0 && imageTexture.mHighResImageStep < 3
		progress: imageTexture.mHighResImageDownloadProgress
		
		MouseArea 
		{
			anchors.fill: parent
			onClicked: (pMouse) =>
			{
				highResLoadingState.hide = true;
			}
		}
	}
}