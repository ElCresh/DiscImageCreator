/* Written by w2k/layout/gen_layout.py from execScsiCmdforFileSystem.cpp: the structure
   types it declares inside functions (PARAM.SFO and SACD tables read
   from the disc), verbatim. Do not edit. */
#pragma once
namespace w2k_local {
typedef struct _sfo_header {
UINT magic; /************ Always PSF */
UINT version; /********** Usually 1.1 */
UINT key_table_start; /** Start offset of key_table */
UINT data_table_start; /* Start offset of data_table */
UINT tables_entries; /*** Number of entries in all tables */
} sfo_header, *psfo_header;
typedef struct _sfo_index_table_entry {
WORD key_offset; /*** param_key offset (relative to start offset of key_table) */
WORD data_fmt; /***** param_data data type */
UINT data_len; /***** param_data used bytes */
UINT data_max_len; /* param_data total bytes */
UINT data_offset; /** param_data offset (relative to start offset of data_table) */
} sfo_index_table_entry, *psfo_index_table_entry;
typedef struct _Locale {
CHAR Language_Code[2];
BYTE Character_Set_Code;
BYTE Reserved;
} Locale;
typedef struct _TextChannel {
BYTE Number_of_Text_Channels;
BYTE Reserved6[7];
Locale locale[8];
} Text_Channel;
typedef struct _Master_TOC {
CHAR Master_TOC_Signature[8];	// 0..15 M_TOC_0_Header
BYTE Major_Version;
BYTE Minor_Version;
BYTE Reserved1[6];
USHORT Album_Set_Size;			// 16..63 Album_Info
USHORT Album_Sequence_Number;
BYTE Reserved2[4];
CHAR Album_Catalog_Number[16];
BYTE Album_Genre[4][4];
BYTE Reserved3[8];
UINT TWOCH_TOC_1_Address;		// 64..127 Disc_Info
UINT TWOCH_TOC_2_Address;
UINT MC_TOC_1_Address;
UINT MC_TOC_2_Address;
BYTE Disc_Flags_Reserved : 7;
BYTE Disc_Flags_Hybrid : 1;
BYTE Reserved4[3];
USHORT TWOCH_TOC_Len;
USHORT MC_TOC_Len;
BYTE Disc_Catalog_Number[16];
BYTE Disc_Genre[4][4];
USHORT Disc_Date_Y;
BYTE Disc_Date_M;
BYTE Disc_Date_D;
UINT Reserved5;
Text_Channel Txt_Ch;
BYTE Disc_WebLink_Info[128];
} Master_TOC;
typedef struct _Master_Text {
CHAR Master_Text_Signature[8];
BYTE Reserved1[8];
USHORT Album_Title_Ptr;
USHORT Album_Artist_Ptr;
USHORT Album_Publisher_Ptr;
USHORT Album_Copyright_Ptr;
USHORT Album_Title_Phonetic_Ptr;
USHORT Album_Artist_Phonetic_Ptr;
USHORT Album_Publisher_Phonetic_Ptr;
USHORT Album_Copyright_Phonetic_Ptr;
USHORT Disc_Title_Ptr;
USHORT Disc_Artist_Ptr;
USHORT Disc_Publisher_Ptr;
USHORT Disc_Copyright_Ptr;
USHORT Disc_Title_Phonetic_Ptr;
USHORT Disc_Artist_Phonetic_Ptr;
USHORT Disc_Publisher_Phonetic_Ptr;
USHORT Disc_Copyright_Phonetic_Ptr;
BYTE Reserved2[16];
} Master_Text;
typedef struct _Area_TOC {
CHAR Area_TOC_Signature[8];	// 0..15 A_TOC_0_Header
BYTE Major_Version;
BYTE Minor_Version;
USHORT Area_TOC_Length;
UINT Reserved1;
UINT Max_Byte_Rate;			// 16..127 Area_Data
BYTE FS_Code;
BYTE Frame_Format : 4;
BYTE Reserved2 : 4;
BYTE Reserved3[10];
BYTE Number_of_Channels;
BYTE Loudspeaker_Config : 5;
BYTE Extra_Setting : 3;
BYTE Max_Available_Channels;
BYTE Reserved4 : 3;
BYTE AMF1 : 1;
BYTE AMF2 : 1;
BYTE AMF3 : 1;
BYTE AMF4 : 1;
BYTE Reserved5 : 1;
BYTE Reserved6[12];
BYTE Track_Attribute : 4;
BYTE Reserved7 : 4;
BYTE Reserved8[15];
BYTE m;
BYTE s;
BYTE f;
BYTE Reserved9;
BYTE Track_Offset;
BYTE Number_of_Track;
BYTE First_Bonus_Track_Number;
BYTE Reserved10;
UINT Track_Area_Start_Address;
UINT Track_Area_End_Address;
Text_Channel Txt_Ch;
BYTE Reserved11[8];
USHORT Track_Text_Ptr;		// 128..143 List_Pointers
USHORT Index_List_Ptr;
USHORT Access_List_Ptr;
USHORT Track_WebLink_List_Ptr;
USHORT Track_List_3_Ptr;
USHORT Set_Of_Playlists_Ptr;
BYTE Reserved12[4];
BYTE Area_Text[1904];
} Area_TOC;
typedef struct _Track_List_1 {
CHAR Track_List_1_Signature[8];
UINT Track_Start_Address[255];
UINT Track_Length[255];
} Track_List_1;
typedef struct _Track_Start_Time {
BYTE m;
BYTE s;
BYTE f;
BYTE Track_Mode;
} Track_Start_Time;
typedef struct _Track_Time_Length {
BYTE m;
BYTE s;
BYTE f;
BYTE Track_Flags;
} Track_Time_Length;
typedef struct _Track_List_2 {
CHAR Track_List_2_Signature[8];
Track_Start_Time Start_Time[255];
Track_Time_Length Time_Length[255];
} Track_List_2;
#pragma pack(push, acc, 1)
typedef struct _Main_Acc_List {
USHORT Access_Flags;
BYTE Entrys[3];
} Main_Acc_List;
typedef struct _Detailed_Access {
BYTE Sub_Entrys[9][3];
} Detailed_Access;
typedef struct _Access_List {
CHAR Access_List_Signature[8];
USHORT N_Entries;
BYTE Main_Step_Size;
BYTE Reserved[5];
Main_Acc_List mAList[6550];
BYTE Reserved2[2];
Detailed_Access dAccess[1213];
BYTE Reserved3[16];
} Access_List;
#pragma pack(pop, acc)
typedef struct _Track_Text {
CHAR Track_Text_Signature[8];
USHORT Track_Text_Item_Ptr[8][255];
} Track_Text;
} // namespace w2k_local
