#include "JoyConDevice.h"
#include "JoyConUtility.h"
#include <iostream>

/// <summary>
/// コンストラクタ
/// </summary>
/// <param name="hdl">デバイスハンドル</param>
/// <param name="isL">左Joy-Conかどうか</param>
JoyConDevice::JoyConDevice(DeviceID id, ControllerType t) :
	ID(id),
	type(t),
	getStickCalibrationData(false),
	getSixAxisCalibrationData(false),
	getSixAxisAccHorizontalOffset(false),
	isSetFullReport(false),
	processedData(),
	LstickCalibrationData(),
	RstickCalibrationData(),
	sixAxisCalibrationData(),
	sixAxisAccHorizontalOffset()
{ }

/// <summary>
/// データを更新する(フル)
/// </summary>
/// <param name="data">生データ</param>
void JoyConDevice::UpdateData(const JoyConRawFullInputData data)
{
	// TODO:生データを加工する
	processedData = ProcessedJoyConFullData(data);
}

/// <summary>
/// スティックの校正値を設定する
/// </summary>
/// <param name="data">スティックデータの校正値</param>
void JoyConDevice::SetStickCalibrationData(StickCalibrationData Ldata, StickCalibrationData Rdata)
{
	LstickCalibrationData = Ldata;
	RstickCalibrationData = Rdata;

	getStickCalibrationData = true;
}

/// <summary>
/// 6軸モーションの校正値を設定する
/// </summary>
/// <param name="data">6軸モーションデータの校正値</param>
void JoyConDevice::SetSixAxisCalibrationData(SixAxisCalibrationData data)
{
	sixAxisCalibrationData = data;
	getSixAxisCalibrationData = true;
}

/// <summary>
/// 6軸モーションのオフセットを設定する
/// </summary>
/// <param name="data">6軸モーションのオフセットデータ</param>
void JoyConDevice::SetSixAxisAccOffsetData(SixAxisAccHorizontalOffset data)
{
	sixAxisAccHorizontalOffset = data;
	getSixAxisAccHorizontalOffset = true;
}

/// <summary>
/// デバイスIDを返す
/// </summary>
/// <returns>デバイスID</returns>
DeviceID JoyConDevice::GetID() const
{
	return ID;
}

/// <summary>
/// バッテリーの状態を返す
/// </summary>
/// <returns>バッテリーの状態を表す列挙子</returns>
BatteryState JoyConDevice::GetBatteryState() const
{
	return processedData.batteryState;
}

/// <summary>
/// ボタンの状態を返す
/// </summary>
/// <param name="type">ボタンの種類</param>
/// <returns>押されている場合は true を返す</returns>
bool JoyConDevice::GetButtonState(ButtonType type) const
{
	return processedData.buttonState[(int)type];
}

/// <summary>
/// スティックデータを返す
/// </summary>
/// <param name="horizontal">垂直方向のデータの格納先</param>
/// <param name="vertical">水平方向のデータの格納先</param>
void JoyConDevice::GetStickData(float* horizontal, float* vertical) const
{
	if (type == ControllerType::JOYCON_LEFT)
	{
		*horizontal = processedData.leftStickHorizontalData;
		*vertical = processedData.leftStickVerticalData;
	}
	else if (type == ControllerType::JOYCON_RIGHT)
	{
		*horizontal = processedData.rightStickHorizontalData;
		*vertical = processedData.rightStickVerticalData;
	}
}

/// <summary>
/// スティックの校正値を取得したかどうかを返す
/// </summary>
/// <returns>取得していたら true を返す</returns>
bool JoyConDevice::IsGetStickCalibrationData() const
{
	return getStickCalibrationData;
}

/// <summary>
/// 6軸モーションの校正値を取得したかどうかを返す
/// </summary>
/// <returns>取得していたら true を返す</returns>
bool JoyConDevice::IsGetSixAxisCalibrationData() const
{
	return getSixAxisCalibrationData;
}

/// <summary>
/// 6軸モーションのオフセットを取得したかどうかを返す
/// </summary>
/// <returns>取得していたら true を返す</returns>
bool JoyConDevice::IsGetSixAxisAccHorizontalOffset() const
{
	return getSixAxisAccHorizontalOffset;
}

/// <summary>
/// JoyConの生データを加工する
/// </summary>
/// <param name="data">生データ</param>
/// <returns>加工後データ</returns>
JoyConProcessedFullData JoyConDevice::ProcessedJoyConFullData(const JoyConRawFullInputData& data)
{
	JoyConProcessedFullData temp = { };

	temp.batteryState = ProcessBatteryData(data.battery);	// バッテリー
	ProcessButtonData(data.buttonState, temp.buttonState);	// ボタンデータ
	if (LstickCalibrationData.isValid)
	{
		temp.leftStickHorizontalData = ProcessStickHorizontalData(data.leftStickHorizontal, LstickCalibrationData.centerX, LstickCalibrationData.minX, LstickCalibrationData.maxX);	// 左スティック水平
		temp.leftStickVerticalData = ProcessStickHorizontalData(data.leftStickVertical, LstickCalibrationData.centerY, LstickCalibrationData.minY, LstickCalibrationData.maxY);	// 左スティック垂直
	}
	else
	{
		temp.leftStickHorizontalData = 0;
		temp.leftStickVerticalData = 0;
	}
	if (RstickCalibrationData.isValid)
	{
		temp.rightStickHorizontalData = ProcessStickHorizontalData(data.rightStickHorizontal, RstickCalibrationData.centerX, RstickCalibrationData.minX, RstickCalibrationData.maxX);	// 右スティック水平
		temp.rightStickVerticalData = ProcessStickHorizontalData(data.rightStickVertical, RstickCalibrationData.centerY, RstickCalibrationData.minY, RstickCalibrationData.maxY);	// 右スティック垂直
	}
	else
	{
		temp.rightStickHorizontalData = 0;
		temp.rightStickVerticalData = 0;
	}

	return temp;
}