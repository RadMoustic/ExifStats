#include "ESImageViewerQuickItem.h"

// ES
#include "ESImage.h"
#include "ESImageCache.h"
#include "ESNetClient.h"

// Qt
#include <QPainter>
#include <QtConcurrent>
#include <QSGSimpleTextureNode>

/********************************************************************************/

/*static*/ std::unique_ptr<QSGTexture> ESImageViewerQuickItem::mMissingTexture;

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
			lDownloadedImage.loadFromData(lRequest->getDownloadedImage(), "JPG");
			if (lESImage->getExif().mOrientation != ESExifOrientation::Unspecified && lESImage->getExif().mOrientation != ESExifOrientation::UpperLeft)
			{
				QTransform lTransform;
				switch (lESImage->getExif().mOrientation)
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
				lDownloadedImage = lDownloadedImage.transformed(lTransform, Qt::SmoothTransformation);
			}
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
