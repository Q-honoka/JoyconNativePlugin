#pragma once

#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <atomic>
#include <string>
#include <mutex>
#include "hidapi.h"
#include "JoyConTypes.h"

/*
*	役割
*	Joy-ConとBluetoothを用いた通信を行う
* 
*	責務
*	・HIDAPIを使用してJoy-Conとの接続を行う
*	・Joy-Conの入力データを取得する
*	・Joy-Conにサブコマンドを送信する
*	・Joy-Conとの接続を切断する
* 
*	情報
* 	
*/

// サブコマンドの種類
enum class SUBCOMMAND_ID
{
	FULLREPORT,
	ENABLE_IMU,
};

class JoyConConnection
{
public:
	JoyConConnection();	// コンストラクタ
	~JoyConConnection();	// デストラクタ
	DeviceInfo ConnectionController();	// コントローラーと接続する
	DeviceInfo ConnectionController(ControllerType type);		// コントローラーと接続する（左右を指定）
	void DisconnectionController(DeviceID id);		// コントローラーの切断処理
	
	// 処理をまとめるための共通関数
	bool SendSubCommand(DeviceID id, uint8_t command, const uint8_t* data, uint8_t dataSize, const uint8_t rumbleData[8]);	// サブコマンドの送信関数
	bool WaitSubcommandReply(DeviceID id, uint8_t command);	// サブコマンド応答待機
	bool ReceivedReport(DeviceID id);	// データ読み取り関数

	// 共通化前
	bool SetFullReportMode(DeviceID id);	// フルレポートモードのサブコマンドを送信する
	bool EnableIMU(DeviceID id);	// IMUを有効にする
	bool GetRawInputData(DeviceID id, JoyConRawFullInputData& inputData);		// コントローラーの最新データを取得する（フルモード）
	bool GetStickCalibrationData(DeviceID id, StickCalibrationData& LcalibrationData, StickCalibrationData& RcalibrationData);	// スティックの校正値を取得する
	bool Get6AxisCalibrationData(DeviceID id, SixAxisCalibrationData& calibrationData);	// 6軸モーションの校正値を取得する
	bool Get6AxisHorizontalOffset(DeviceID id, SixAxisAccHorizontalOffset& offsetData);	// 6軸モーションの水平オフセットを取得する
	bool SuccessInit() const;		// HIDAPIの初期化に成功したか
	bool EnableVibration(DeviceID id);			// 振動を有効にする
	bool SendRumble(DeviceID id, RumbleParameter param, ControllerType type);	// 振動データを送信する

private:
	bool ReadSPIFlash(DeviceID id, uint32_t address, uint8_t size, uint8_t* out);	// SPIフラッシュ解析
	struct ControllerInfo
	{
		hid_device* handle;		// デバイスハンドル
		std::string path;		// パス
		uint8_t packetNumber;	// パケット番号
		std::mutex mtx;			// 競合回避用mutex
	};
	std::atomic<DeviceID> nextDeviceID;		// デバイスID
	bool successInit;	// 初期化に成功したか
	std::unordered_map<DeviceID, ControllerInfo> devices;		// 接続しているデバイス
	std::unordered_set<std::string> devicePaths;			// 接続しているデバイスのパス

	DeviceID CreateDeviceID();		// デバイスIDの作成
	int GetProductID(ControllerType type);		// プロダクトIDを取得する
	ControllerType GetControllerType(int productID);	// コントローラーの種類を取得する
	DeviceInfo ConnectionControllerImpl(std::optional<ControllerType> requestType);	// コントローラーと接続する内部関数
	EncodedRumbleData Encode(RumbleParameter param);	// 振動情報をエンコードする
};