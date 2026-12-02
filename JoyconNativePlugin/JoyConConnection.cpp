#include "JoyConConnection.h"
#include <iostream>

constexpr int VENDOR_NINTENDO = 0x057E;		// 任天堂のベンダーID
constexpr int PRODUCT_JOYCON_L = 0x2006;	// Joy-Con(L)のプロダクトID
constexpr int PRODUCT_JOYCON_R = 0x2007;	// Joy-Con(R)のプロダクトID

constexpr int DEFAULT_BUF_SIZE = 0x40;		// 標準データサイズ

constexpr int INPUTREPORT_ID = 0x03;	// 入力モードのID
constexpr int SUBCOMMAND_DATA_FULLREPORT = 0x30;	// フルレポートモードのサブコマンドデータ
constexpr int IMU_ID = 0x40;	// IMUモードのID
constexpr int ENABLE_IMU = 0x01;	// IMUの有効化

constexpr int LSTICK_CALIBRATION_START_INDEX = 20;	// 左スティックの校正値の開始インデックス
constexpr int RSTICK_CALIBRATION_START_INDEX = 29;	// 右スティックの校正値の開始インデックス

constexpr int RUMBLE_BUF_SIZE = 4;			// 振動データのサイズ
constexpr int LEFT_RUMBLE_START_IDX = 2;	// 左Joy-Conの振動データの先頭インデックス
constexpr int RIGHT_RUMBLE_START_IDX = 6;	// 右Joy-Conの振動データの先頭インデックス

/// <summary>
/// uint16_tをint16_tに変換する
/// </summary>
/// <param name="value">変換するuint16_tの値</param>
/// <returns>変換されたint16_tの値</returns>
int16_t uint16_to_int16(uint16_t value)
{
	int16_t result;
	char* valuePtr = (char*)&value, * resultPtr = (char*)&result;
	memcpy(resultPtr, valuePtr, sizeof(value));
	return result;
}

/// <summary>
/// コンストラクタ
/// </summary>
JoyConConnection::JoyConConnection() :
	nextDeviceID(0),
	successInit(false),
	devices()
{
	// HIDAPIの初期化
	successInit = hid_init() == 0;
}

/// <summary>
/// デストラクタ
/// </summary>
JoyConConnection::~JoyConConnection()
{
	// HIDAPIを終了する
	hid_exit();
}

/// <summary>
/// コントローラーと接続する
/// </summary>
/// <returns>デバイス情報</returns>
DeviceInfo JoyConConnection::ConnectionController()
{
	// コントローラーの種類の指定なしで接続する
	return ConnectionControllerImpl(std::nullopt);
}

/// <summary>
/// 指定したコントローラーと接続する
/// </summary>
/// <param name="type">コントローラーの種類</param>
/// <returns>デバイス情報</returns>
DeviceInfo JoyConConnection::ConnectionController(ControllerType type)
{
	// コントローラーの種類を指定して接続する
	return ConnectionControllerImpl(type);
}

/// <summary>
/// コントローラーとの接続を切断する
/// </summary>
/// <param name="id">切断したいコントローラーのデバイスID</param>
void JoyConConnection::DisconnectionController(DeviceID id)
{
	std::lock_guard<std::mutex> lock(devices[id].mtx);
	hid_close(devices[id].handle);
}

bool JoyConConnection::SendSubCommand(DeviceID id)
{

}

bool JoyConConnection::WaitSubcommandReply(DeviceID id)
{

}

bool JoyConConnection::ReceivedReport(DeviceID id)
{

}

/// <summary>
/// SPIフラッシュを読み取る
/// </summary>
/// <param name="id">デバイスID</param>
/// <param name="address">アドレス</param>
/// <param name="size">サイズ</param>
/// <param name="out">データ格納先</param>
/// <returns>成功した場合 true を返す</returns>
bool JoyConConnection::ReadSPIFlash(DeviceID id, uint32_t address, uint8_t size, uint8_t* out)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	buf[10] = 0x10;		// SPI読み取り
	// 読み取り開始位置アドレス
	buf[11] = address & 0xFF;
	buf[12] = (address >> 8) & 0xFF;
	buf[13] = (address >> 16) & 0xFF;
	buf[14] = (address >> 24) & 0xFF;
	// 読み取るサイズ
	buf[15] = size;

	// 送信結果が0未満なら、取得失敗
	int result = 0;
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result < 0)
		return false;

	// パケット番号を更新する
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
	}

	bool isFound = false;
	int count = 0;
	while (count < 10)
	{
		// 読み取ったデータが0より大きいなら処理を続ける
		{
			std::lock_guard<std::mutex> lock(devices[id].mtx);
			result = hid_read(devices[id].handle, buf, DEFAULT_BUF_SIZE);
		}

		if (result > 0)
		{
			// 応答がなければ取得失敗
			uint32_t responseAddress = (
				static_cast<uint32_t>(buf[15]) |
				(static_cast<uint32_t>(buf[16]) << 8) |
				(static_cast<uint32_t>(buf[17]) << 16) |
				(static_cast<uint32_t>(buf[18]) << 24));
			// 目的のアドレスのデータを受信したらループを抜ける
			if (responseAddress == address)
			{
				isFound = true;
				break;
			}
		}

		count++;
	}

	// 応答が返ってきていない、もしくはアドレスが異なる場合は処理を終える
	if (buf[0] != 0x21 || isFound == false) return false;

	// データを格納する
	memcpy(out, &buf[20], size);

	return true;
}

/// <summary>
/// フルレポートモードのサブコマンドを送信する
/// </summary>
/// <param name="id">フルモードにするデバイスのデバイスID</param>
/// <returns>成功したかどうか</returns>
bool JoyConConnection::SetFullReportMode(DeviceID id)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	std::lock_guard<std::mutex> lock(devices[id].mtx);
	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	// 振動データ
	buf[2] = 0x00;
	buf[3] = 0x01;
	buf[4] = 0x40;
	buf[5] = 0x40;
	buf[6] = 0x00;
	buf[7] = 0x01;
	buf[8] = 0x40;
	buf[9] = 0x40;

	buf[10] = INPUTREPORT_ID;		// 入力レポート
	buf[11] = SUBCOMMAND_DATA_FULLREPORT;		// フルレポートモード

	// サブコマンドを送信できたかどうかを返す
	if (hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE) >= 0)
	{
		// パケット番号を更新する
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
		return true;
	}

	return false;
}

/// <summary>
/// IMUを有効にする
/// </summary>
/// <param name="id">デバイスID</param>
/// <returns>有効化できた場合 true を返す</returns>
bool JoyConConnection::EnableIMU(DeviceID id)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	std::lock_guard<std::mutex> lock(devices[id].mtx);
	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;

	buf[10] = 0x40;		// IMUの状態
	buf[11] = 0x01;		// 有効

	printf("サブコマンド送信\n");
	for (int i = 0; i < DEFAULT_BUF_SIZE; i++)
	{
		printf("%02X ", buf[i]);
	}
	printf("\n");

	// サブコマンドを送信できたかどうかを返す
	if (hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE) >= 0)
	{
		// パケット番号を更新する
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
		return true;
	}

	return false;
}

/// <summary>
/// コントローラーの最新データを取得する（フルモード）
/// </summary>
/// <param name="id">取得したいデバイスのID</param>
/// <param name="inputData">取得したデータの格納先の参照</param>
/// <returns>取得できたか</returns>
bool JoyConConnection::GetRawInputData(DeviceID id, JoyConRawFullInputData& inputData)
{
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	int result = 0;
	// 受け取ったデータサイズが0より大きいなら処理を続ける
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_read(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result > 0)
	{
		printf("受け取ったデータ\n");
		for (int i = 0; i < DEFAULT_BUF_SIZE; i++)
		{
			printf("%02X ", buf[i]);
		}
		printf("\n");

		// データが正しく受け取ることができていない場合は、falseを返す
		if (buf[0] != 0x30 && buf[0] != 0x21) return false;

		// 生データを分けて格納する
		inputData.inputReportID = buf[0];
		inputData.timer = buf[1];

		inputData.battery = (buf[2] & 0xF0);
		inputData.connection = (buf[2] & 0x0F);

		inputData.buttonState[0] = buf[3];
		inputData.buttonState[1] = buf[4];
		inputData.buttonState[2] = buf[5];

		inputData.leftStickHorizontal = buf[6] | ((buf[7] & 0xF) << 8);
		inputData.leftStickVertical = (buf[7] >> 4) | (buf[8] << 4);

		inputData.rightStickHorizontal = buf[9] | ((buf[10] & 0xF) << 8);
		inputData.rightStickVertical = (buf[10] >> 4) | (buf[11] << 4);

		inputData.rumble = buf[12];

		inputData.accelX = buf[13] | (buf[14] << 8);
		inputData.accelY = buf[15] | (buf[16] << 8);
		inputData.accelZ = buf[17] | (buf[18] << 8);

		inputData.gyro1 = buf[19] | (buf[20] << 8);
		inputData.gyro2 = buf[21] | (buf[22] << 8);
		inputData.gyro3 = buf[23] | (buf[24] << 8);

		inputData.prevAccelX = buf[25] | (buf[26] << 8);
		inputData.prevAccelY = buf[27] | (buf[28] << 8);
		inputData.prevAccelZ = buf[29] | (buf[30] << 8);

		inputData.prevGyro1 = buf[31] | (buf[32] << 8);
		inputData.prevGyro2 = buf[33] | (buf[34] << 8);
		inputData.prevGyro3 = buf[35] | (buf[36] << 8);

		inputData.priorAccelX = buf[37] | (buf[38] << 8);
		inputData.priorAccelY = buf[39] | (buf[40] << 8);
		inputData.priorAccelZ = buf[41] | (buf[42] << 8);

		inputData.priorGyro1 = buf[43] | (buf[44] << 8);
		inputData.priorGyro2 = buf[45] | (buf[46] << 8);
		inputData.priorGyro3 = buf[47] | (buf[48] << 8);

		return true;
	}

	return false;
}

/// <summary>
/// スティックの校正値を取得する
/// </summary>
/// <param name="id">取得したいデバイスのID</param>
/// <param name="calibrationData">校正値の格納先の参照</param>
/// <returns>取得できたか</returns>
bool JoyConConnection::GetStickCalibrationData(DeviceID id, StickCalibrationData& LcalibrationData, StickCalibrationData& RcalibrationData)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	buf[10] = 0x10;		// SPI読み取り
	// 読み取り開始位置アドレス x603D
	buf[11] = 0x3D;
	buf[12] = 0x60;
	buf[13] = 0x00;
	buf[14] = 0x00;
	// 読み取るサイズ
	buf[15] = 18;

	// 送信結果が0未満なら、取得失敗
	int result = 0;
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result < 0)
		return false;

	// パケット番号を更新する
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
	}

	// 読み取ったデータが0より大きいなら処理を続ける
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_read(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result > 0)
	{
		// 応答がなければ取得失敗
		if (buf[0] != 0x21 || buf[14] != 0x10) return false;

		// 左スティックの校正値
		uint16_t decoded[6];

		decoded[0] = (buf[LSTICK_CALIBRATION_START_INDEX + 1] << 8) & 0xF00 | buf[LSTICK_CALIBRATION_START_INDEX];
		decoded[1] = (buf[LSTICK_CALIBRATION_START_INDEX + 2] << 4) | (buf[LSTICK_CALIBRATION_START_INDEX + 1] >> 4);
		decoded[2] = (buf[LSTICK_CALIBRATION_START_INDEX + 4] << 8) & 0xF00 | buf[LSTICK_CALIBRATION_START_INDEX + 3];
		decoded[3] = (buf[LSTICK_CALIBRATION_START_INDEX + 5] << 4) | (buf[LSTICK_CALIBRATION_START_INDEX + 4] >> 4);
		decoded[4] = (buf[LSTICK_CALIBRATION_START_INDEX + 7] << 8) & 0xF00 | buf[LSTICK_CALIBRATION_START_INDEX + 6];
		decoded[5] = (buf[LSTICK_CALIBRATION_START_INDEX + 8] << 4) | (buf[LSTICK_CALIBRATION_START_INDEX + 7] >> 4);

		// 無効な校正値が含まれていないか確認する
		for (int i = 0; i < 6; i++)
		{
			if (decoded[i] == 0xFFF)
			{
				decoded[i] = 0;
				LcalibrationData.isValid = false;
			}
		}

		LcalibrationData.centerX = decoded[2];
		LcalibrationData.centerY = decoded[3];
		LcalibrationData.maxX = LcalibrationData.centerX + decoded[0];
		LcalibrationData.maxY = LcalibrationData.centerY + decoded[1];
		LcalibrationData.minX = LcalibrationData.centerX - decoded[4];
		LcalibrationData.minY = LcalibrationData.centerY - decoded[5];

		// 右スティックの校正値
		decoded[0] = (buf[RSTICK_CALIBRATION_START_INDEX + 1] << 8) & 0xF00 | buf[RSTICK_CALIBRATION_START_INDEX];
		decoded[1] = (buf[RSTICK_CALIBRATION_START_INDEX + 2] << 4) | (buf[RSTICK_CALIBRATION_START_INDEX + 1] >> 4);
		decoded[2] = (buf[RSTICK_CALIBRATION_START_INDEX + 4] << 8) & 0xF00 | buf[RSTICK_CALIBRATION_START_INDEX + 3];
		decoded[3] = (buf[RSTICK_CALIBRATION_START_INDEX + 5] << 4) | (buf[RSTICK_CALIBRATION_START_INDEX + 4] >> 4);
		decoded[4] = (buf[RSTICK_CALIBRATION_START_INDEX + 7] << 8) & 0xF00 | buf[RSTICK_CALIBRATION_START_INDEX + 6];
		decoded[5] = (buf[RSTICK_CALIBRATION_START_INDEX + 8] << 4) | (buf[RSTICK_CALIBRATION_START_INDEX + 7] >> 4);

		// 無効な校正値が含まれていないか確認する
		for (int i = 0; i < 6; i++)
		{
			if (decoded[i] == 0xFFF)
			{
				decoded[i] = 0;
				RcalibrationData.isValid = false;
			}
		}

		RcalibrationData.centerX = decoded[0];
		RcalibrationData.centerY = decoded[1];
		RcalibrationData.maxX = RcalibrationData.centerX + decoded[4];
		RcalibrationData.maxY = RcalibrationData.centerY + decoded[5];
		RcalibrationData.minX = RcalibrationData.centerX - decoded[2];
		RcalibrationData.minY = RcalibrationData.centerY - decoded[3];
		return true;
	}

	return false;
}

/// <summary>
/// 6軸モーションの校正値を取得する
/// </summary>
/// <param name="id">取得したいデバイスのID</param>
/// <param name="calibrationData">校正値の格納先の参照</param>
/// <returns>取得できたか</returns>
bool JoyConConnection::Get6AxisCalibrationData(DeviceID id, SixAxisCalibrationData& calibrationData)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	buf[10] = 0x10;		// SPI読み取り
	// 読み取り開始位置アドレス x6020
	buf[11] = 0x20;
	buf[12] = 0x60;
	buf[13] = 0x00;
	buf[14] = 0x00;
	// 読み取るサイズ
	buf[15] = 24;

	// 送信結果が0未満なら、取得失敗
	int result = 0;
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result < 0)
		return false;

	// パケット番号を更新する
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
	}

	bool isFound = false;
	int count = 0;
	while (count < 10)
	{
		// 読み取ったデータが0より大きいなら処理を続ける
		{
			std::lock_guard<std::mutex> lock(devices[id].mtx);
			result = hid_read(devices[id].handle, buf, DEFAULT_BUF_SIZE);
		}

		if (result > 0)
		{
			// 応答がなければ取得失敗
			uint32_t address = (
				static_cast<uint32_t>(buf[15]) |
				(static_cast<uint32_t>(buf[16]) << 8) |
				(static_cast<uint32_t>(buf[17]) << 16) |
				(static_cast<uint32_t>(buf[18]) << 24));
			// 目的のアドレスのデータを受信したらループを抜ける
			if (address == 0x6020)
			{
				isFound = true;
				break;
			}
		}

		count++;
	}

	if (buf[0] != 0x21 || isFound == false) return false;

	int16_t calib[12];
	int idx = 20;

	for (int i = 0; i < 12; i++)
	{
		calib[i] = uint16_to_int16(buf[idx + i * 2] | (buf[idx + i * 2 + 1] << 8));
	}

	SixAxisCalibrationData data = { 0 };
	data.accelOrigin[0] = calib[0];
	data.accelOrigin[1] = calib[1];
	data.accelOrigin[2] = calib[2];

	data.accelSensitivityCoeff[0] = calib[3];
	data.accelSensitivityCoeff[1] = calib[4];
	data.accelSensitivityCoeff[2] = calib[5];

	data.gyroOrigin[0] = calib[6];
	data.gyroOrigin[1] = calib[7];
	data.gyroOrigin[2] = calib[8];

	data.gyroSensitivityCoeff[0] = calib[9];
	data.gyroSensitivityCoeff[1] = calib[10];
	data.gyroSensitivityCoeff[2] = calib[11];

	calibrationData = data;

	return true;
}

/// <summary>
/// 6軸モーションのオフセットを取得する
/// </summary>
/// <param name="id">取得したいデバイスのID</param>
/// <param name="offsetData">オフセットの格納先の参照</param>
/// <returns>取得できたか</returns>
bool JoyConConnection::Get6AxisHorizontalOffset(DeviceID id, SixAxisAccHorizontalOffset& offsetData)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	buf[10] = 0x10;		// SPI読み取り
	// 読み取り開始位置アドレス x6080
	buf[11] = 0x80;
	buf[12] = 0x60;
	buf[13] = 0x00;
	buf[14] = 0x00;
	// 読み取るサイズ
	buf[15] = 6;

	// 送信結果が0未満なら、取得失敗
	int result = 0;
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		result = hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE);
	}

	if (result < 0)
		return false;

	// パケット番号を更新する
	{
		std::lock_guard<std::mutex> lock(devices[id].mtx);
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
	}

	bool isFound = false;
	int count = 0;
	while (count < 10)
	{
		// 読み取ったデータが0より大きいなら処理を続ける
		{
			std::lock_guard<std::mutex> lock(devices[id].mtx);
			result = hid_read(devices[id].handle, buf, DEFAULT_BUF_SIZE);
		}

		if (result > 0)
		{
			// 応答がなければ取得失敗
			uint32_t address = (
				static_cast<uint32_t>(buf[15]) |
				(static_cast<uint32_t>(buf[16]) << 8) |
				(static_cast<uint32_t>(buf[17]) << 16) |
				(static_cast<uint32_t>(buf[18]) << 24));
			// 目的のアドレスのデータを受信したらループを抜ける
			if (address == 0x6080)
			{
				isFound = true;
				break;
			}
		}

		count++;
	}

	if (buf[0] != 0x21 || isFound == false) return false;

	SixAxisAccHorizontalOffset data = { 0 };
	data.x = uint16_to_int16(buf[20] | (buf[21] << 8));
	data.y = uint16_to_int16(buf[22] | (buf[23] << 8));
	data.z = uint16_to_int16(buf[24] | (buf[25] << 8));

	offsetData = data;

	return true;
}

/// <summary>
/// HIDAPIの初期化に成功したかどうかを返す
/// </summary>
/// <returns>成功：true</returns>
bool JoyConConnection::SuccessInit() const
{
	return successInit;
}

/// <summary>
/// 振動機能を有効化する
/// </summary>
/// <param name="id">有効化するデバイスのハンドル</param>
/// <returns>実行結果</returns>
bool JoyConConnection::EnableVibration(DeviceID id)
{
	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;
	buf[10] = 0x48;		// 振動機能
	buf[11] = 0x01;		// 有効化する

	// サブコマンドの送信結果を返す
	std::lock_guard<std::mutex> lock(devices[id].mtx);
	if (hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE) >= 0)
	{
		// パケット番号を更新する
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
		return true;
	}

	return false;
}

/// <summary>
/// 振動データを送信する
/// </summary>
/// <param name="id">振動させるデバイスのハンドル</param>
/// <param name="param">振動データ</param>
/// <returns>実行結果</returns>
bool JoyConConnection::SendRumble(DeviceID id, RumbleParameter param, ControllerType type)
{
	// 渡されたデータをエンコードする
	EncodedRumbleData encodedData = Encode(param);

	// 送信するデータ
	uint8_t buf[DEFAULT_BUF_SIZE] = { 0 };

	buf[0] = 0x01;
	buf[1] = devices[id].packetNumber;

	// Joy-Conのタイプごとに適切な場所にデータを入れる
	if (type == ControllerType::JOYCON_LEFT)
	{
		// 振動データを4バイト分コピーする
		for (int i = 0; i < RUMBLE_BUF_SIZE; i++)
		{
			buf[LEFT_RUMBLE_START_IDX + i] = encodedData.data[i];
		}
	}
	else if (type == ControllerType::JOYCON_RIGHT)
	{
		// 振動データを4バイト分コピーする
		for (int i = 0; i < RUMBLE_BUF_SIZE; i++)
		{
			buf[RIGHT_RUMBLE_START_IDX + i] = encodedData.data[i];
		}
	}

	// サブコマンドの送信結果を返す
	std::lock_guard<std::mutex> lock(devices[id].mtx);
	if (hid_write(devices[id].handle, buf, DEFAULT_BUF_SIZE) >= 0)
	{
		// パケット番号を更新する
		devices[id].packetNumber = (devices[id].packetNumber + 1) & 0x0F;
		return true;
	}

	return false;
}

/// <summary>
/// デバイスID生成して返す
/// </summary>
/// <returns>デバイスID</returns>
DeviceID JoyConConnection::CreateDeviceID()
{
	// 加算前の値が返される
	return nextDeviceID.fetch_add(1);
}

/// <summary>
/// 種類に応じたプロダクトIDを取得する
/// </summary>
/// <param name="type">コントローラーの種類</param>
/// <returns>プロダクトID</returns>
int JoyConConnection::GetProductID(ControllerType type)
{
	switch (type)
	{
	case ControllerType::JOYCON_LEFT:
		return PRODUCT_JOYCON_L;
	case ControllerType::JOYCON_RIGHT:
		return PRODUCT_JOYCON_R;
	default:
		return -1;
	}
}

/// <summary>
/// プロダクトIDからコントローラーの種類を取得する
/// </summary>
/// <param name="productID">プロダクトID</param>
/// <returns>コントローラーの種類</returns>
ControllerType JoyConConnection::GetControllerType(int productID)
{
	switch (productID)
	{
	case PRODUCT_JOYCON_L:
		return ControllerType::JOYCON_LEFT;
	case PRODUCT_JOYCON_R:
		return ControllerType::JOYCON_RIGHT;
	default:
		return ControllerType::JOYCON_LEFT;
	}
}

/// <summary>
/// コントローラーと接続する内部関数
/// </summary>
/// <param name="type">コントローラーのタイプの有無</param>
/// <returns>デバイス情報</returns>
DeviceInfo JoyConConnection::ConnectionControllerImpl(std::optional<ControllerType> requestType)
{
	// 接続されているすべてのHIDデバイスを取得
	hid_device_info* devInfo = hid_enumerate(0, 0);
	hid_device_info* device = devInfo;

	// デバイスハンドル
	hid_device* handle = nullptr;

	while (device)
	{
		// Joy-Conのみ調べる
		if (device->vendor_id == VENDOR_NINTENDO)
		{
			// タイプが指定されている場合は、プロダクトIDを調べる
			if (requestType)
			{
				// プロダクトIDが一致しなければ、次のデバイスを調べる
				if (device->product_id != GetProductID(*requestType))
				{
					device = device->next;
					continue;
				}
			}

			// すでに開いたことのあるデバイスなら、次のデバイスを調べる
			if (devicePaths.contains(device->path))
			{
				device = device->next;
				continue;
			}

			// デバイスを開く
			handle = hid_open_path(device->path);

			// ハンドルが存在しない場合は、次のデバイスを調べる
			if (!handle)
			{
				device = device->next;
				continue;
			}
			hid_set_nonblocking(handle, 1);

			// ハンドルとパスの登録
			DeviceID id = CreateDeviceID();
			devices.try_emplace(id, handle, device->path, 0);
			devicePaths.insert(std::string(device->path));

			// 入力モードをフルに変更して、IMUを有効化する
			bool isFullReportMode = SetFullReportMode(id);
			bool enableIMU = EnableIMU(id);
			if (isFullReportMode && enableIMU)
			{
				// デバイス情報を作成して返す
				return
				{
					id,
					GetControllerType(device->product_id),
					true
				};
			}
		}

		device = device->next;
	}

	// 見つからなかったら接続失敗を返す
	return
	{
		0,
		ControllerType::JOYCON_LEFT,
		false
	};
}

/// <summary>
/// 振動の情報をエンコードしてJoy-Conが理解できるデータにする
/// </summary>
/// <param name="param">振動情報</param>
/// <returns>エンコードしたデータ</returns>
EncodedRumbleData JoyConConnection::Encode(RumbleParameter param)
{
	uint16_t highFrequency;		// 高周波帯域の周波数
	uint8_t highAmplitude;		// 高周波帯域の振幅
	uint16_t lowFrequency;		// 低周波帯域の周波数
	uint8_t lowAmplitude;		// 低周波帯域の振幅

	// 周波数を変換
	float hf = param.highBandFrequency;
	if (hf < 0.0f)
		hf = 0.0f;
	else if (hf > 1252.0f)
		hf = 1252.0f;
	uint8_t encodedHexFreq = (uint8_t)round(log2((double)hf / 10.0f) * 32.0f);

	highFrequency = (encodedHexFreq - 0x60) * 4;
	lowFrequency = encodedHexFreq - 0x40;

	// 振幅を変換
	float amp = param.highBandAmplitude;
	uint8_t encodedHexAmp = 0;
	if (amp > 0.23f)
		encodedHexAmp = (uint8_t)round(log2f(amp * 8.7f) * 32.f);
	else if (amp > 0.12f)
		encodedHexAmp = (uint8_t)round(log2f(amp * 17.f) * 16.f);

	highAmplitude = encodedHexAmp * 2;
	lowAmplitude = encodedHexAmp / 2 + 64;

	EncodedRumbleData rumbleData;
	rumbleData.data[0] = highFrequency & 0xFF;
	rumbleData.data[1] = highAmplitude + ((highFrequency >> 8) & 0xFF);
	rumbleData.data[2] = lowFrequency + ((lowAmplitude >> 8) & 0xFF);
	rumbleData.data[3] = lowAmplitude & 0xFF;

	return rumbleData;
}