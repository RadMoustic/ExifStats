#pragma once

// ExifStats
#include "ESNetClientHandler.h"

// Qt
#include <QObject>
#include <QImage>
#include <QAbstractSocket>

// Stl
#include <mutex>
#include <vector>

/********************************************************************************/
/********************************************************************************/
/********************************************************************************/

class QTcpSocket;
class ESImage;
class ESNetClientOriginalImageDownloadRequest;

/********************************************************************************/
/********************************************************************************/
/********************************************************************************/

class ESNetClientOriginalImageDownloadRequestInternal : public QObject
{
	friend class ESNetClientOriginalImageDownloadRequest;

	Q_OBJECT

signals:
	/********************************* SIGNALS ***********************************/

	void finished(const QByteArray& pImage);
	void lastMessageChanged(ESNetClientHandler::Message pLastMessage);
	void downloadProgress(float pProgress);

private:
	/********************************* METHODS ***********************************/

	ESNetClientOriginalImageDownloadRequestInternal(const QString& pImageHash, const QString& pImageFileName, bool pOriginalRes);
	virtual ~ESNetClientOriginalImageDownloadRequestInternal() override;

	void cancelRequest();
	void process();
	void readbytes();
	void handleerror(QAbstractSocket::SocketError pError);
	void finish(const QByteArray& pImage);

	/******************************** ATTRIBUTES **********************************/

	ESNetClientHandler::Message mLastMessage;
	QTcpSocket* mSocket;
	QString mImageHash;
	QString mImageFileName;
	bool mAwaitingChallenge;
	quint32 mExpectedImageSize;
	int mRetryCount;
	bool mIsCancelled;
	bool mOriginalRes;
};

/********************************************************************************/
/********************************************************************************/
/********************************************************************************/

class ESNetClientOriginalImageDownloadRequest : public QObject
{
	Q_OBJECT

public:
	quint64 mLastUsedImage;
	static QString msServerAddress;
	static quint16 msServerPort;

	/********************************* METHODS ***********************************/

	static void initialize();
	static void setServerAddressAndPort(QString pAddress, quint16 pPort);
	static void setPassword(const QString& pPassword);
	static QString getSaltedPassword();
	static std::shared_ptr<ESNetClientOriginalImageDownloadRequest> downloadHighResImage(const std::shared_ptr<ESImage>& pImage, bool pOriginalRes);

	virtual ~ESNetClientOriginalImageDownloadRequest() override;

	void cancelRequest();
	void process();

	const ESNetClientHandler::Message& getLastMessage() const;
	const bool hasFailed() const;
	const bool isFinished() const;
	const bool isOriginalRes() const;
	const QByteArray& getDownloadedImage() const;

	std::shared_ptr<ESImage> getImage() const;

	static void garbageCollectRequests(bool pClearAll = false);

signals:
	/********************************* SIGNALS ***********************************/

	void lastMessageChanged(ESNetClientHandler::Message pLastMessage);
	void finished(const ESNetClientOriginalImageDownloadRequest& pRequest);
	void downloadProgress(float pProgress);

private:
	/********************************* METHODS ***********************************/

	ESNetClientOriginalImageDownloadRequest(const std::shared_ptr<ESImage>& pImage, bool pOriginalRes);
	void onInternalRequestFinished(const QByteArray& pImage);
	void onInternalRequestLastMessageChanged(ESNetClientHandler::Message pLastMessage);

	/******************************** ATTRIBUTES **********************************/

	std::weak_ptr<ESImage> mParentImage;
	ESNetClientOriginalImageDownloadRequestInternal* mInternalRequest;
	QByteArray mDownloadedImage;
	std::atomic_bool mIsFinished;
	ESNetClientHandler::Message mLastMessage;
	bool mIsOriginalRes;

	static QString msServerSaltedPassword;
	static std::mutex msActiveRequestsMutex;
	static std::vector<std::weak_ptr<ESNetClientOriginalImageDownloadRequest>> msActiveRequests;
};
