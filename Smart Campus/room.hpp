#ifndef INCLUDE_ROOM
#define INCLUDE_ROOM
#include<iostream>
#include"linked_list.hpp"
#include"struct.hpp"
#include"database.hpp"
class RoomList{
private:
    Database& db;
    LinkList<Room> r;
public:
    RoomList(Database& db): db(db){
        string sql = "SELECT r.room_code, r.capacity, rt.room_type FROM Room r JOIN room_type rt ON r.type_id = rt.type_id;";
        r = db.runQuery<Room>(sql);
    }
    LinkList<Room>& getRooms(){
        return r;
    }
    void displayAllRoom(){
        r.display();
    }
};



#endif // NOT_INCLUDE_ROOM
