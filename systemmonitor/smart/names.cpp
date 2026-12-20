// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: common names of the ATA SMART attributes. Attribute meanings are
// vendor-defined; these are the generally used names, with the solid-state variant
// where SSDs commonly reuse an id. Unknown ids are shown as "Unknown attribute".
#include "smart.hpp"

namespace luvarek::smart
{
std::string attributeName(int id, bool solidState)
{
    switch (id)
    {
    case 1: return "Raw_Read_Error_Rate";
    case 2: return "Throughput_Performance";
    case 3: return "Spin_Up_Time";
    case 4: return "Start_Stop_Count";
    case 5: return solidState ? "Reallocated_Block_Count" : "Reallocated_Sector_Ct";
    case 6: return "Read_Channel_Margin";
    case 7: return "Seek_Error_Rate";
    case 8: return "Seek_Time_Performance";
    case 9: return "Power_On_Hours";
    case 10: return "Spin_Retry_Count";
    case 11: return "Calibration_Retry_Count";
    case 12: return "Power_Cycle_Count";
    case 13: return "Read_Soft_Error_Rate";
    case 22: return "Helium_Level";
    case 100: return solidState ? "Gigabytes_Erased" : "Unknown_Attribute";
    case 160: return "Uncorrectable_Sector_Count";
    case 161: return "Valid_Spare_Block_Count";
    case 163: return "Initial_Bad_Block_Count";
    case 164: return "Total_Erase_Count";
    case 165: return "Max_Erase_Count";
    case 166: return "Min_Erase_Count";
    case 167: return "Average_Erase_Count";
    case 168: return "SATA_Phy_Error_Count";
    case 169: return solidState ? "Remaining_Lifetime_Perc" : "Unknown_Attribute";
    case 170: return solidState ? "Available_Reservd_Space" : "Unknown_Attribute";
    case 171: return solidState ? "Program_Fail_Count" : "Unknown_Attribute";
    case 172: return solidState ? "Erase_Fail_Count" : "Unknown_Attribute";
    case 173: return solidState ? "Wear_Leveling_Count" : "Unknown_Attribute";
    case 174: return "Unexpect_Power_Loss_Ct";
    case 175: return "Program_Fail_Count_Chip";
    case 176: return "Erase_Fail_Count_Chip";
    case 177: return "Wear_Leveling_Count";
    case 178: return "Used_Rsvd_Blk_Cnt_Chip";
    case 179: return "Used_Rsvd_Blk_Cnt_Tot";
    case 180: return "Unused_Rsvd_Blk_Cnt_Tot";
    case 181: return "Program_Fail_Cnt_Total";
    case 182: return "Erase_Fail_Count_Total";
    case 183: return "Runtime_Bad_Block";
    case 184: return "End-to-End_Error";
    case 187: return "Reported_Uncorrect";
    case 188: return "Command_Timeout";
    case 189: return "High_Fly_Writes";
    case 190: return "Airflow_Temperature_Cel";
    case 191: return "G-Sense_Error_Rate";
    case 192: return "Power-Off_Retract_Count";
    case 193: return "Load_Cycle_Count";
    case 194: return "Temperature_Celsius";
    case 195: return "Hardware_ECC_Recovered";
    case 196: return "Reallocated_Event_Count";
    case 197: return "Current_Pending_Sector";
    case 198: return "Offline_Uncorrectable";
    case 199: return "UDMA_CRC_Error_Count";
    case 200: return "Multi_Zone_Error_Rate";
    case 201: return "Soft_Read_Error_Rate";
    case 202: return solidState ? "Percent_Lifetime_Remain" : "Data_Address_Mark_Errs";
    case 203: return "Run_Out_Cancel";
    case 204: return "Soft_ECC_Correction";
    case 205: return "Thermal_Asperity_Rate";
    case 206: return "Flying_Height";
    case 207: return "Spin_High_Current";
    case 208: return "Spin_Buzz";
    case 209: return "Offline_Seek_Performnce";
    case 210: return "Vibration_During_Write";
    case 211: return "Vibration_During_Write";
    case 212: return "Shock_During_Write";
    case 220: return "Disk_Shift";
    case 221: return "G-Sense_Error_Rate";
    case 222: return "Loaded_Hours";
    case 223: return "Load_Retry_Count";
    case 224: return "Load_Friction";
    case 225: return "Load_Cycle_Count";
    case 226: return "Load-in_Time";
    case 227: return "Torq-amp_Count";
    case 228: return "Power-off_Retract_Count";
    case 230: return solidState ? "Media_Wearout_Indicator" : "Head_Amplitude";
    case 231: return solidState ? "SSD_Life_Left" : "Temperature_Celsius";
    case 232: return solidState ? "Available_Reservd_Space" : "Unknown_Attribute";
    case 233: return solidState ? "Media_Wearout_Indicator" : "Unknown_Attribute";
    case 234: return "Unknown_Attribute";
    case 235: return solidState ? "POR_Recovery_Count" : "Unknown_Attribute";
    case 240: return solidState ? "Unknown_SSD_Attribute" : "Head_Flying_Hours";
    case 241: return "Total_LBAs_Written";
    case 242: return "Total_LBAs_Read";
    case 243: return "Total_LBAs_Written_Expanded";
    case 244: return "Total_LBAs_Read_Expanded";
    case 246: return "Total_Host_Sector_Write";
    case 247: return "Host_Program_Page_Count";
    case 248: return solidState ? "Percent_Life_Remaining" : "Unknown_Attribute";
    case 249: return solidState ? "NAND_Writes_1GiB" : "Unknown_Attribute";
    case 250: return "Read_Error_Retry_Rate";
    case 251: return "Minimum_Spares_Remaining";
    case 252: return "Newly_Added_Bad_Flash_Block";
    case 254: return "Free_Fall_Sensor";
    default: return "Unknown_Attribute";
    }
}
} // namespace luvarek::smart
