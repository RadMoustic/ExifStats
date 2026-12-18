#include "ESImageViewerQuickItem.h"

// ES
#include "ESImage.h"
#include "ESImageCache.h"
#include "ESNetClient.h"

// Qt
#include <QPainter>
#include <QtConcurrent>
#include <QSGSimpleTextureNode>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif // Q_OS_ANDROID
#include <QStandardPaths>

/********************************************************************************/

/*static*/ std::unique_ptr<QSGTexture> ESImageViewerQuickItem::mMissingTexture;

/********************************************************************************/

#ifdef Q_OS_ANDROID

namespace
{

	constexpr const char* cProviderSuffix = ".qtprovider";
	constexpr jint cFlagGrantReadUriPermission = 1;

}

void cleanupOldClipboardFiles(const QString& pDirPath, const QString& pKeepFileName)
{
	QDir lDir(pDirPath);
	const QFileInfoList lEntries = lDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
	for (const QFileInfo& lEntry : lEntries)
	{
		if (lEntry.fileName() != pKeepFileName)
		{
			QFile::remove(lEntry.absoluteFilePath());
		}
	}
}

bool copyJpegBytesToAndroidClipboard(const QByteArray& pJpegData)
{
	if (pJpegData.isEmpty())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: input JPEG data is empty";
		return false;
	}

	const QString lCacheDirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/clipboard");
	QDir lDir;
	if (!lDir.mkpath(lCacheDirPath))
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to create cache directory" << lCacheDirPath;
		return false;
	}

	const qint64 lStamp = QDateTime::currentMSecsSinceEpoch();
	const QString lFileName = QStringLiteral("shared_%1.jpg").arg(lStamp);
	const QString lFilePath = lCacheDirPath + QLatin1Char('/') + lFileName;
	QFile lOutFile(lFilePath);
	if (!lOutFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to open output file" << lFilePath;
		return false;
	}

	if (lOutFile.write(pJpegData) != pJpegData.size())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to write full JPEG data to" << lFilePath;
		return false;
	}
	lOutFile.close();

	cleanupOldClipboardFiles(lCacheDirPath, lFileName);

	QJniObject lContext = QJniObject::callStaticObjectMethod(
		"org/qtproject/qt/android/QtNative",
		"activity",
		"()Landroid/app/Activity;");
	if (!lContext.isValid())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to obtain Android activity context";
		return false;
	}

	QJniObject lPackageName = lContext.callObjectMethod("getPackageName", "()Ljava/lang/String;");
	if (!lPackageName.isValid())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to retrieve package name";
		return false;
	}

	const QString lAuthorityStr = lPackageName.toString() + QString::fromLatin1(cProviderSuffix);
	QJniObject lAuthority = QJniObject::fromString(lAuthorityStr);
	QJniObject lFile = QJniObject(
		"java/io/File",
		"(Ljava/lang/String;)V",
		QJniObject::fromString(lFilePath).object());

	QJniObject lUri = QJniObject::callStaticObjectMethod(
		"androidx/core/content/FileProvider",
		"getUriForFile",
		"(Landroid/content/Context;Ljava/lang/String;Ljava/io/File;)Landroid/net/Uri;",
		lContext.object(),
		lAuthority.object(),
		lFile.object());
	if (!lUri.isValid())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: FileProvider.getUriForFile returned invalid URI for" << lFilePath;
		return false;
	}

	QJniObject lResolver = lContext.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
	QJniObject lLabel = QJniObject::fromString(QStringLiteral("Image"));
	QJniObject lClipData = QJniObject::callStaticObjectMethod(
		"android/content/ClipData",
		"newUri",
		"(Landroid/content/ContentResolver;Ljava/lang/CharSequence;Landroid/net/Uri;)Landroid/content/ClipData;",
		lResolver.object(),
		lLabel.object(),
		lUri.object());
	if (!lClipData.isValid())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: ClipData.newUri returned invalid object";
		return false;
	}

	lContext.callMethod< void >(
		"grantUriPermission",
		"(Ljava/lang/String;Landroid/net/Uri;I)V",
		QJniObject::fromString(QStringLiteral("com.android.systemui")).object(),
		lUri.object(),
		cFlagGrantReadUriPermission);

	QJniObject lClipboardService = QJniObject::getStaticObjectField< jstring >(
		"android/content/Context",
		"CLIPBOARD_SERVICE");
	QJniObject lClipboardManager = lContext.callObjectMethod(
		"getSystemService",
		"(Ljava/lang/String;)Ljava/lang/Object;",
		lClipboardService.object());
	if (!lClipboardManager.isValid())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: failed to acquire ClipboardManager";
		return false;
	}

	lClipboardManager.callMethod< void >(
		"setPrimaryClip",
		"(Landroid/content/ClipData;)V",
		lClipData.object());

	QJniEnvironment lEnv;
	if (lEnv.checkAndClearExceptions())
	{
		qWarning() << "copyJpegBytesToAndroidClipboard: JNI exception occurred while setting primary clip";
		return false;
	}

	return true;
}

bool copyImageToAndroidClipboard(const QImage& pImage)
{
	if (pImage.isNull())
	{
		qWarning() << "copyImageToAndroidClipboard: input image is null";
		return false;
	}

	QByteArray lJpegBytes;
	QBuffer lBuffer(&lJpegBytes);
	if (!lBuffer.open(QIODevice::WriteOnly))
	{
		qWarning() << "copyImageToAndroidClipboard: failed to open memory buffer for JPEG encoding";
		return false;
	}

	constexpr int cJpegQuality = 90;
	if (!pImage.save(&lBuffer, "JPG", cJpegQuality))
	{
		qWarning() << "copyImageToAndroidClipboard: failed to encode QImage to JPEG";
		return false;
	}
	lBuffer.close();

	return copyJpegBytesToAndroidClipboard(lJpegBytes);
}

#endif // Q_OS_ANDROID

/********************************************************************************/

ESImageViewerQuickItem::ESImageViewerQuickItem()
	: mValid(false)
	, mDataHasChanged(false)
	, mOriginalResHasChanged(false)
	, mImageRatio(1.f)
	, mImageWidth(-1)
	, mImageHeight(-1)
	, mShutterSpeedValue(-1)
	, mFNumber(-1)
	, mFocalLengthIn35mm(-1)
	, mFocalLength(-1)
	, mOrientation(-1)
	, mISOSpeedRatings(-1)
	, mDownloadOriginalRes(false)
	, mHighResImageStep(StepNone)
	, mHighResImageDownloadProgress(0.f)
	, mUpdateTexture(false)
{
	setFlag(ItemHasContents, true);
}

/********************************************************************************/

void ESImageViewerQuickItem::downloadOriginalImage(QString pImagePath, bool pHighPriority)
{
	if(!pImagePath.isEmpty())
	{
		std::shared_ptr<ESImage> lImage = ESImageCache::getInstance().getImage(pImagePath);
		if(!lImage)
			return;
		if (mCurrentOriginalImageDownloadRequest && mCurrentOriginalImageDownloadRequest == lImage->mOriginalImageDownloadRequest)
			return;

		if (pHighPriority)
		{
			if (mCurrentOriginalImageDownloadRequest)
			{
				// Postpone the current request
				mOriginalDownloadRequests.push_front(mCurrentOriginalImageDownloadRequest->getImage()->getImagePath());

				mCurrentOriginalImageDownloadRequest->cancelRequest();
				mCurrentOriginalImageDownloadRequest = nullptr;
			}

			mOriginalDownloadRequests.push_front(pImagePath);
		}
		else
		{
			mOriginalDownloadRequests.push_back(pImagePath);
		}

		if(!mCurrentOriginalImageDownloadRequest)
			startNextOriginalImageDownloadRequest();
	}
}

/********************************************************************************/

void ESImageViewerQuickItem::cancelAllDownloadRequests()
{
	mOriginalDownloadRequests.clear();
	if(mCurrentOriginalImageDownloadRequest)
	{
		mCurrentOriginalImageDownloadRequest->cancelRequest();
		mCurrentOriginalImageDownloadRequest = nullptr;
	}
}

/********************************************************************************/

void ESImageViewerQuickItem::copyImageToClipboard()
{
	if (mImage && mImage->getImage())
	{
		bool hasHighResImage = mImage->mOriginalImageDownloadRequest && !mImage->mOriginalImageDownloadRequest->getDownloadedImage().isNull();
#ifdef Q_OS_ANDROID
		if (hasHighResImage && mImage->getExif().mOrientation == ESExifOrientation::UpperLeft)
		{
			copyJpegBytesToAndroidClipboard(mImage->mOriginalImageDownloadRequest->getDownloadedImage());
		}
		else
		{
			QImage lImage = loadDownloadedImage(mImage);
			if (lImage.isNull())
				lImage = *mImage->getImage().get();

			copyImageToAndroidClipboard(lImage);
		}

#endif // Q_OS_ANDROID
	}
}

/********************************************************************************/

void ESImageViewerQuickItem::startNextOriginalImageDownloadRequest()
{
	if(mCurrentOriginalImageDownloadRequest || mOriginalDownloadRequests.empty())
		return;

	QString lImagePath = mOriginalDownloadRequests.front();
	mOriginalDownloadRequests.pop_front();

	std::shared_ptr<ESImage> lImage = ESImageCache::getInstance().getImage(lImagePath);
	if(lImage && (!lImage->mOriginalImageDownloadRequest || lImage->mOriginalImageDownloadRequest->hasFailed() || (!lImage->mOriginalImageDownloadRequest->isOriginalRes() && mDownloadOriginalRes)) && !lImage->getImageHash().isEmpty())
	{
		if (lImage == mImage)
		{
			setHighResImageStep(StepStarted);
			setHighResImageDownloadProgress(0.f);
		}
		lImage->mOriginalImageDownloadRequest = ESNetClientOriginalImageDownloadRequest::downloadHighResImage(lImage, mDownloadOriginalRes);
		mCurrentOriginalImageDownloadRequest = lImage->mOriginalImageDownloadRequest;
		connect(lImage->mOriginalImageDownloadRequest.get(), &ESNetClientOriginalImageDownloadRequest::lastMessageChanged, this,
			[this, lImage](ESNetClientHandler::Message pLastMessage)
			{
				if(lImage == mImage)
				{
					setHighResImageStep(pLastMessage);
				}
			}, Qt::DirectConnection);
		connect(lImage->mOriginalImageDownloadRequest.get(), &ESNetClientOriginalImageDownloadRequest::downloadProgress, this,
			[this, lImage](float pProgress)
			{
				if(lImage == mImage)
				{
					setHighResImageDownloadProgress(pProgress);
				}
			}, Qt::DirectConnection);
		connect(lImage->mOriginalImageDownloadRequest.get(), &ESNetClientOriginalImageDownloadRequest::finished, this,
			[this, lImage](const ESNetClientOriginalImageDownloadRequest& /*pRequest*/)
			{
				if (lImage == mImage)
					onHighResImageDownloaded();

				mCurrentOriginalImageDownloadRequest = nullptr;
				startNextOriginalImageDownloadRequest();
			}, Qt::QueuedConnection);
	}
	else
	{
		if (lImage && lImage->mOriginalImageDownloadRequest)
		{
			if (lImage->mOriginalImageDownloadRequest->isFinished() && !lImage->mOriginalImageDownloadRequest->getDownloadedImage().isNull())
				setHighResImageStep(StepFinished);
			else
				setHighResImageStep(StepStarted);
		}
		else if(lImage->getImageHash().isEmpty())
			setHighResImageStep(StepNoHash);
		startNextOriginalImageDownloadRequest();
	}
}

/********************************************************************************/

QImage ESImageViewerQuickItem::loadDownloadedImage(std::shared_ptr<ESImage> pImage)
{
	QImage lResult;
	if (pImage && pImage->mOriginalImageDownloadRequest && !pImage->mOriginalImageDownloadRequest->getDownloadedImage().isNull())
	{
		lResult.loadFromData(pImage->mOriginalImageDownloadRequest->getDownloadedImage(), "JPG");
		if (pImage->getExif().mOrientation != ESExifOrientation::Unspecified && pImage->getExif().mOrientation != ESExifOrientation::UpperLeft)
		{
			QTransform lTransform;
			switch (pImage->getExif().mOrientation)
			{
			case ESExifOrientation::UpperRight:
				lTransform.rotate(90);
				break;
			case ESExifOrientation::LowerRight:
				lTransform.rotate(180);
				break;
			case ESExifOrientation::LowerLeft:
				lTransform.rotate(270);
				break;
			default:
				break;
			}
			lResult = lResult.transformed(lTransform, Qt::SmoothTransformation);
		}
	}

	return lResult;
}

/********************************************************************************/

/*virtual*/ QSGNode* ESImageViewerQuickItem::updatePaintNode(QSGNode* pOldNode, UpdatePaintNodeData* /*pData*/) /*override*/
{
	QSGSimpleTextureNode* lNode = static_cast<QSGSimpleTextureNode*>(pOldNode);

	updateInternal();

	if (mValid && mImage && mImage->isLoaded() && mUpdateTexture)
	{
		// Keep refs to avoid race conditions with the image being unloaded while painting
		std::shared_ptr<ESImage> lESImage = mImage;
		std::shared_ptr<ESNetClientOriginalImageDownloadRequest> lRequest = lESImage->mOriginalImageDownloadRequest;

		bool lHasHighResImage = lRequest && !lRequest->hasFailed() && lRequest->isFinished() && !lRequest->getDownloadedImage().isNull();
		QImage lDownloadedImage;
		if (lHasHighResImage)
		{
			lDownloadedImage = loadDownloadedImage(lESImage);
		}
		const QImage* lImage = lHasHighResImage ? &lDownloadedImage : lESImage->getImage().get();

		if (!lNode)
		{
			lNode = new QSGSimpleTextureNode();
		}

		QSGTexture* lTexture = window()->createTextureFromImage(*lImage, QQuickWindow::TextureHasMipmaps);
		lTexture->setFiltering(QSGTexture::Linear);
		lTexture->setMipmapFiltering(QSGTexture::Linear);
		lNode->setTexture(lTexture);
		lNode->setOwnsTexture(true);

		mUpdateTexture = false;
	}
	else if (!lNode)
	{
		if (!mMissingTexture)
		{
			QImage lImage(20,20, QImage::Format_RGB888);
			lImage.fill(Qt::gray);
			mMissingTexture.reset(window()->createTextureFromImage(lImage));
		}
		lNode = new QSGSimpleTextureNode();
		lNode->setTexture(mMissingTexture.get());
		lNode->setOwnsTexture(false);
	}

	lNode->setRect(boundingRect());
	return lNode;
}

/********************************************************************************/

void ESImageViewerQuickItem::onHighResImageDownloaded()
{
	if(mImage->mOriginalImageDownloadRequest && !mImage->mOriginalImageDownloadRequest->getDownloadedImage().isNull())
	{
		setHighResImageStep(StepFinished);

		mDataHasChanged = true;
		update();
	}
}
/********************************************************************************/

void ESImageViewerQuickItem::updateInternal()
{
	mValid = true;

	if(!mValid)
		return;

	if (mDataHasChanged || mOriginalResHasChanged)
	{
		std::lock_guard<std::mutex> lLock(mImageMutex);

		if(mDataHasChanged)
		{
			if(mImage)
				disconnect(mImageLoadedConnection);
			mImage = ESImageCache::getInstance().getImage(mImagePath);
			assert(mImage);
		}

		if(mImage)
		{
			if(mImage->mOriginalImageDownloadRequest && !mImage->mOriginalImageDownloadRequest->isOriginalRes() && mDownloadOriginalRes)
				mImage->mOriginalImageDownloadRequest.reset();
			if (mImage->mOriginalImageDownloadRequest && !mImage->mOriginalImageDownloadRequest->getDownloadedImage().isNull())
				setHighResImageStep(StepFinished);
			else if(mImage->getImageHash().isEmpty())
				setHighResImageStep(StepNoHash);
			else
			{	
				setHighResImageStep(StepStarted);
				downloadOriginalImage(mImagePath, true);
			}
		}

		if(mImage->mOriginalImageDownloadRequest)
			mImage->mOriginalImageDownloadRequest->mLastUsedImage = QDateTime::currentMSecsSinceEpoch();

		if(mDataHasChanged)
		{
			const ESUsefullExif& lExif = mImage->getExif();
			setImageWidth(lExif.getOrientedWidth());
			setImageHeight(lExif.getOrientedHeight());
			setImageRatio(mImage->getRatio());
			setCameraModel(lExif.mCameraModel.getString());
			setLensModel(lExif.mLensModel.getString());
			setDateTime(QDateTime::fromSecsSinceEpoch(lExif.mDateTime).toString("yyyy/MM/dd hh:mm:ss"));
			setShutterSpeedValue(lExif.mShutterSpeedValue);
			setFNumber(lExif.mFNumber);
			if(lExif.mGeoLocationGuessed)
				setGeoLocation(QGeoCoordinate(0,0));
			else
				setGeoLocation(QGeoCoordinate(lExif.mGeoLocation.mLatitude, lExif.mGeoLocation.mLongitude));
			setFocalLengthIn35mm(lExif.mFocalLengthIn35mm);
			setFocalLength(lExif.mFocalLength);
			setOrientation(lExif.mOrientation);
			setISOSpeedRatings(lExif.mISOSpeedRatings);

			mImage->updateLastUsed();
			if (!mImage->isLoaded() && !mImage->isLoading())
				mImage->loadImage();
			update();
			mImageLoadedConnection = connect(mImage.get(), &ESImage::imageLoadedOrCanceled, this, [this]()
			{
				update();
			});

			mUpdateTexture = true;
		}
	}

	mDataHasChanged = false;
	mOriginalResHasChanged = false;
}
